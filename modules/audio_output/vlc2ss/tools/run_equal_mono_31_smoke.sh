#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
# Default is the deprecated VLC 4 development harness, retained only for
# historical regression coverage.
BUILD_DIR="${VLC2SS_BUILD_DIR:-$ROOT/build-v2}"
SMOKE_DIR="$BUILD_DIR/vlc2ss-equal-mono-31-smoke"
SMOKE_TMP="$SMOKE_DIR/tmp"
FIXTURE="$SMOKE_DIR/stereo_440_660_4s.wav"
OUTPUT="$SMOKE_DIR/vlc2ss-equal-mono-31.f32"
LOG="$SMOKE_DIR/vlc-equal-mono-31.log"
TELEMETRY="$SMOKE_DIR/telemetry-active.json"
TELEMETRY_FIRST="$SMOKE_DIR/telemetry-first-active.json"
TELEMETRY_AFTER_EXIT="$SMOKE_DIR/telemetry-after-exit.json"
TELEMETRY_SAMPLES="$SMOKE_DIR/telemetry-samples.ndjson"
BUILD_LOG="$SMOKE_DIR/build.log"
ACTIVE_PROFILE="$SMOKE_DIR/active-profile-equal-mono.json"

mkdir -p "$SMOKE_DIR"
rm -rf "$SMOKE_TMP"
mkdir -p "$SMOKE_TMP"
export TMPDIR="$SMOKE_TMP"
: > "$BUILD_LOG"

if ! meson compile -C "$BUILD_DIR" \
    vlc2ss_plugin dummy_plugin filesystem_plugin wav_plugin araw_plugin \
    bin/vlc-static vlc2ss-telemetry-dump vlc2ss-headless-play \
    >>"$BUILD_LOG" 2>&1; then
    echo "FAIL: VLC2SS telemetry build failed" >&2
    echo "Build log: $BUILD_LOG" >&2
    exit 1
fi

python3 "$SCRIPT_DIR/make_smoke_fixture.py" "$FIXTURE" \
    --seconds 4.0 \
    --sample-rate 48000 >/dev/null

rm -f "$OUTPUT" "$LOG" "$TELEMETRY" "$TELEMETRY_FIRST" "$TELEMETRY_AFTER_EXIT" \
      "$TELEMETRY_SAMPLES" "$ACTIVE_PROFILE"

cat > "$ACTIVE_PROFILE" <<'JSON'
{
  "schema_version": 1,
  "renderer_id": "auto",
  "renderer_mode": "equal_mono_31",
  "production_coreaudio_device_uid": "not-set",
  "production_coreaudio_device_name_snapshot": "not set",
  "production_output_channel_start": 0,
  "production_output_channel_count": 31,
  "monitor_enabled": true,
  "monitor_coreaudio_device_uid": "system-default",
  "monitor_coreaudio_device_name_snapshot": "System Default",
  "monitor_output_channel_start": 0,
  "monitor_output_channel_count": 2,
  "monitor_downmix_policy": "dolby-loro-minus3db-v1",
  "sample_rate_policy": "follow-vlc",
  "buffer_policy": "vlc-default",
  "fallback_policy": "fail-closed",
  "telemetry_enabled": true
}
JSON

"$BUILD_DIR/bin/vlc2ss-telemetry-dump" --json --watch --interval-ms 5 \
    >"$TELEMETRY_SAMPLES" 2>/dev/null &
WATCH_PID="$!"

stop_watcher() {
    if kill -0 "$WATCH_PID" >/dev/null 2>&1; then
        kill "$WATCH_PID" >/dev/null 2>&1 || true
        wait "$WATCH_PID" >/dev/null 2>&1 || true
    fi
}

sleep 0.02
(
    cd "$SMOKE_DIR"
    VLC2SS_RENDERER_ROOT="$ROOT/modules/audio_output/vlc2ss/renderers" \
    VLC2SS_ACTIVE_PROFILE_PATH="$ACTIVE_PROFILE" \
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" "$BUILD_DIR/bin/vlc2ss-headless-play" \
        "$FIXTURE" \
        "$OUTPUT" \
        >"$LOG" 2>&1
) &
VLC_PID="$!"

VLC_STATUS=0
wait "$VLC_PID" || VLC_STATUS="$?"
stop_watcher
if [ "$VLC_STATUS" -ne 0 ]; then
    echo "FAIL: VLC exited with status $VLC_STATUS" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

if ! python3 - "$TELEMETRY_SAMPLES" "$TELEMETRY_FIRST" "$TELEMETRY" <<'PY'
import json
import pathlib
import sys

samples_path = pathlib.Path(sys.argv[1])
first_path = pathlib.Path(sys.argv[2])
best_path = pathlib.Path(sys.argv[3])

first = None
best = None
for line in samples_path.read_text(encoding="utf-8").splitlines():
    if not line.strip():
        continue
    try:
        sample = json.loads(line)
    except json.JSONDecodeError:
        continue
    levels = sample.get("output_levels") or []
    has_meter_signal = any(
        level.get("sample_peak_linear", 0) > 0 or
        level.get("rms_linear", 0) > 0
        for level in levels
    )
    ok = (
        sample.get("status") == "active"
        and sample.get("renderer_id") == "equal_mono_31"
        and sample.get("rendered_frames", 0) > 0
        and sample.get("timing_report_count", 0) > 0
        and sample.get("sequence", 0) > 0
        and has_meter_signal
    )
    if not ok:
        continue
    if first is None:
        first = sample
    if best is None or sample.get("rendered_frames", 0) >= best.get("rendered_frames", 0):
        best = sample

if first is None or best is None:
    raise SystemExit(1)

first_path.write_text(json.dumps(first, indent=2) + "\n", encoding="utf-8")
best_path.write_text(json.dumps(best, indent=2) + "\n", encoding="utf-8")
PY
then
    echo "FAIL: active equal_mono_31 telemetry was not observed" >&2
    echo "Telemetry samples: $TELEMETRY_SAMPLES" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

python3 "$SCRIPT_DIR/verify_equal_mono_31.py" \
    --fixture "$FIXTURE" \
    --raw "$OUTPUT" \
    --telemetry "$TELEMETRY"

PROVIDER="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["provider_id"])' "$TELEMETRY")"
set +e
"$BUILD_DIR/bin/vlc2ss-telemetry-dump" --json --once --provider "$PROVIDER" >"$TELEMETRY_AFTER_EXIT" 2>/dev/null
AFTER_EXIT_STATUS="$?"
set -e
python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); code=int(sys.argv[2]); ok=code != 0 and d.get("status") in ("no_provider", "stale"); sys.exit(0 if ok else 1)' "$TELEMETRY_AFTER_EXIT" "$AFTER_EXIT_STATUS"

echo "PASS: VLC2SS equal_mono_31 telemetry smoke"
echo "Fixture: $FIXTURE"
echo "Rendered output: $OUTPUT"
echo "Telemetry: $TELEMETRY"
echo "Telemetry after exit: $TELEMETRY_AFTER_EXIT"
echo "Log: $LOG"
echo "Build log: $BUILD_LOG"
