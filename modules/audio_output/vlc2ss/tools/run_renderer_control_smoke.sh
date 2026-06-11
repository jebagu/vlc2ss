#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
# Default is the deprecated VLC 4 development harness, retained only for
# historical regression coverage.
BUILD_DIR="${VLC2SS_BUILD_DIR:-$ROOT/build-v2}"
SMOKE_DIR="$BUILD_DIR/vlc2ss-renderer-control-smoke"
SMOKE_TMP="$SMOKE_DIR/tmp"
FIXTURE="$SMOKE_DIR/stereo_440_660_8s.wav"
OUTPUT="$SMOKE_DIR/vlc2ss-renderer-control.f32"
LOG="$SMOKE_DIR/vlc-renderer-control.log"
BUILD_LOG="$SMOKE_DIR/build.log"
TELEMETRY_EQUAL="$SMOKE_DIR/telemetry-equal-mono.json"
TELEMETRY_AUTO="$SMOKE_DIR/telemetry-auto.json"
CONTROL_GET="$SMOKE_DIR/control-get.txt"
CONTROL_SET="$SMOKE_DIR/control-set-equal-mono.txt"
CONTROL_PROBE="$SMOKE_DIR/control-probe-production.txt"
CONTROL_MONITOR_PROBE="$SMOKE_DIR/control-probe-monitor.txt"
CONTROL_ROUTE="$SMOKE_DIR/control-route-test.txt"
CONTROL_BACKEND_DIAGNOSTICS="$SMOKE_DIR/control-backend-diagnostics.txt"
CONTROL_RELOAD="$SMOKE_DIR/control-reload-profile.txt"
CONTROL_RESTART="$SMOKE_DIR/control-restart.txt"
COREAUDIO_FAIL_LOG="$SMOKE_DIR/vlc-coreaudio-fail-closed.log"
ACTIVE_PROFILE="$SMOKE_DIR/active-profile.json"

mkdir -p "$SMOKE_DIR"
rm -rf "$SMOKE_TMP"
mkdir -p "$SMOKE_TMP"
export TMPDIR="$SMOKE_TMP"
: > "$BUILD_LOG"

if ! meson compile -C "$BUILD_DIR" \
    vlc2ss_plugin dummy_plugin filesystem_plugin wav_plugin araw_plugin \
    bin/vlc-static vlc2ss-telemetry-dump vlc2ss-headless-play \
    >>"$BUILD_LOG" 2>&1; then
    echo "FAIL: VLC2SS control smoke build failed" >&2
    echo "Build log: $BUILD_LOG" >&2
    exit 1
fi

python3 "$SCRIPT_DIR/make_smoke_fixture.py" "$FIXTURE" \
    --seconds 8.0 \
    --sample-rate 48000 >/dev/null

rm -f "$OUTPUT" "$LOG" "$TELEMETRY_EQUAL" "$TELEMETRY_AUTO" \
      "$CONTROL_GET" "$CONTROL_SET" "$CONTROL_PROBE" "$CONTROL_ROUTE" \
      "$CONTROL_MONITOR_PROBE" "$CONTROL_RELOAD" "$CONTROL_RESTART" \
      "$COREAUDIO_FAIL_LOG" "$ACTIVE_PROFILE"

cat >"$ACTIVE_PROFILE" <<'JSON'
{
  "schema_version": 1,
  "renderer_id": "auto",
  "renderer_mode": "equal_mono_31",
  "production_coreaudio_device_uid": "not-set",
  "production_coreaudio_device_name_snapshot": "not set",
  "production_output_channel_start": 0,
  "production_output_channel_count": 31,
  "monitor_enabled": true,
  "monitor_coreaudio_device_uid": "monitor-preview",
  "monitor_coreaudio_device_name_snapshot": "Monitor Preview",
  "monitor_output_channel_start": 0,
  "monitor_output_channel_count": 2,
  "monitor_downmix_policy": "dolby-loro-minus3db-v1",
  "sample_rate_policy": "follow-vlc",
  "buffer_policy": "vlc-default",
  "fallback_policy": "fail-closed",
  "telemetry_enabled": true
}
JSON

(
    cd "$ROOT"
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" \
    VLC2SS_ACTIVE_PROFILE_PATH="$ACTIVE_PROFILE" \
    "$BUILD_DIR/bin/vlc2ss-headless-play" \
        "$FIXTURE" \
        "$OUTPUT" \
        >"$LOG" 2>&1
) &
VLC_PID="$!"

cleanup() {
    if kill -0 "$VLC_PID" >/dev/null 2>&1; then
        wait "$VLC_PID" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT

FOUND_EQUAL=0
for _ in $(seq 1 120); do
    if "$BUILD_DIR/bin/vlc2ss-telemetry-dump" --json --once >"$TELEMETRY_EQUAL.tmp" 2>/dev/null; then
        if python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); levels=d.get("monitor_levels") or []; has_signal=all(level.get("sample_peak_linear",0)>0 or level.get("rms_linear",0)>0 for level in levels); ok=d.get("status")=="active" and d.get("renderer_id")=="equal_mono_31" and d.get("provider_id") and d.get("rendered_frames",0)>0 and d.get("production_device_name")=="not set" and d.get("production_channel_start")==0 and d.get("production_channel_count")==31 and d.get("monitor_route_state")=="preview-only" and d.get("monitor_channel_count")==2 and d.get("monitor_downmix_policy")=="dolby-loro-minus3db-v1" and len(levels)==2 and has_signal; sys.exit(0 if ok else 1)' "$TELEMETRY_EQUAL.tmp"; then
            mv "$TELEMETRY_EQUAL.tmp" "$TELEMETRY_EQUAL"
            FOUND_EQUAL=1
            break
        fi
    fi
    sleep 0.05
done
rm -f "$TELEMETRY_EQUAL.tmp"
if [ "$FOUND_EQUAL" -ne 1 ]; then
    echo "FAIL: active equal_mono_31 provider was not observed" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

PROVIDER="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["provider_id"])' "$TELEMETRY_EQUAL")"
CONTROL_REG="$SMOKE_TMP/vlc2ss/vlc-controls/${PROVIDER}.control"

for _ in $(seq 1 80); do
    [ -f "$CONTROL_REG" ] && break
    sleep 0.05
done
if [ ! -f "$CONTROL_REG" ]; then
    echo "FAIL: control registry was not created: $CONTROL_REG" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

send_control() {
    python3 - "$CONTROL_REG" "$1" <<'PY'
import pathlib
import socket
import sys

registry = pathlib.Path(sys.argv[1])
command = sys.argv[2]
socket_path = None
for line in registry.read_text().splitlines():
    if line.startswith("socket_path="):
        socket_path = line.split("=", 1)[1]
        break
if not socket_path:
    raise SystemExit("missing socket_path")

sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    sock.connect(socket_path)
    sock.sendall((command + "\n").encode("utf-8"))
    print(sock.recv(4096).decode("utf-8"), end="")
finally:
    sock.close()
PY
}

send_control "get_renderer_mode" >"$CONTROL_GET"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "active_renderer=equal_mono_31" in text; sys.exit(0 if ok else 1)' "$CONTROL_GET"

send_control "set_renderer_mode equal_mono_31" >"$CONTROL_SET"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "requested_renderer=equal_mono_31" in text and "restart_required=0" in text; sys.exit(0 if ok else 1)' "$CONTROL_SET"

send_control "probe_production_route" >"$CONTROL_PROBE"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "coreaudio_probe=1" in text and "probe_route=production" in text and "physical_proof=0" in text and "probe_output_buffers=" in text and "probe_sample_rate_match=" in text and "probe_format_facts_ready=" in text and "probe_count=31" in text; sys.exit(0 if ok else 1)' "$CONTROL_PROBE"

send_control "probe_monitor_route" >"$CONTROL_MONITOR_PROBE"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "coreaudio_probe=1" in text and "probe_route=monitor" in text and "physical_proof=0" in text and "probe_output_buffers=" in text and "probe_sample_rate_match=" in text and "probe_format_facts_ready=" in text and "probe_count=2" in text; sys.exit(0 if ok else 1)' "$CONTROL_MONITOR_PROBE"

send_control "route_test production_31" >"$CONTROL_ROUTE"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "route_test=1" in text and "route_test_target=production_31" in text and "route_test_state=validation_only" in text and "physical_proof=0" in text and "route_test_expected_route=production_single_output" in text and "route_test_channel_index=30" in text and "route_test_start=30" in text and "route_test_count=1" in text and "route_test_result=not_run" in text and "route_test_low_level=1" in text and "route_test_operator_gate_required=1" in text and "route_test_operator_approved=0" in text; sys.exit(0 if ok else 1)' "$CONTROL_ROUTE"

send_control "backend_diagnostics" >"$CONTROL_BACKEND_DIAGNOSTICS"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "backend_diagnostics=1" in text and "backend_diagnostics_available=0" in text and "backend_stream_open=0" in text and "physical_proof=0" in text; sys.exit(0 if ok else 1)' "$CONTROL_BACKEND_DIAGNOSTICS"

python3 - "$ACTIVE_PROFILE" <<'PY'
import json
import pathlib
import sys

path = pathlib.Path(sys.argv[1])
profile = json.loads(path.read_text())
profile["renderer_mode"] = "auto"
path.write_text(json.dumps(profile, indent=2, sort_keys=True) + "\n")
PY

send_control "reload_active_profile" >"$CONTROL_RELOAD"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "active_profile_reloaded=1" in text and "requested_renderer=auto" in text and "restart_required=1" in text; sys.exit(0 if ok else 1)' "$CONTROL_RELOAD"

send_control "restart_output_if_required" >"$CONTROL_RESTART"
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok=text.startswith("ok ") and "restart_requested=1" in text; sys.exit(0 if ok else 1)' "$CONTROL_RESTART"

FOUND_AUTO=0
for _ in $(seq 1 160); do
    if "$BUILD_DIR/bin/vlc2ss-telemetry-dump" --json --once >"$TELEMETRY_AUTO.tmp" 2>/dev/null; then
        if python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); levels=d.get("monitor_levels") or []; ok=d.get("status")=="active" and d.get("renderer_id")=="vlc_stereo" and d.get("input_layout_name")=="Stereo" and d.get("rendered_frames",0)>0 and d.get("production_device_name")=="not set" and d.get("production_channel_count")==31 and d.get("monitor_route_state")=="preview-only" and d.get("monitor_downmix_policy")=="dolby-loro-minus3db-v1" and len(levels)==2; sys.exit(0 if ok else 1)' "$TELEMETRY_AUTO.tmp"; then
            mv "$TELEMETRY_AUTO.tmp" "$TELEMETRY_AUTO"
            FOUND_AUTO=1
            break
        fi
    fi
    sleep 0.05
done
rm -f "$TELEMETRY_AUTO.tmp"
if [ "$FOUND_AUTO" -ne 1 ]; then
    echo "FAIL: auto renderer telemetry was not observed after restart" >&2
    echo "Control get: $CONTROL_GET" >&2
    echo "Control set: $CONTROL_SET" >&2
    echo "Control production probe: $CONTROL_PROBE" >&2
    echo "Control monitor probe: $CONTROL_MONITOR_PROBE" >&2
    echo "Control route test: $CONTROL_ROUTE" >&2
    echo "Control restart: $CONTROL_RESTART" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

VLC_STATUS=0
wait "$VLC_PID" || VLC_STATUS="$?"
trap - EXIT
if [ "$VLC_STATUS" -ne 0 ]; then
    echo "FAIL: VLC exited with status $VLC_STATUS" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

(
    cd "$ROOT"
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" \
    VLC2SS_ACTIVE_PROFILE_PATH="$ACTIVE_PROFILE" \
    "$BUILD_DIR/bin/vlc2ss-headless-play" \
        "$FIXTURE" \
        "$SMOKE_DIR/coreaudio-unused.f32" \
        coreaudio \
        >"$COREAUDIO_FAIL_LOG" 2>&1
) || true
python3 -c 'import sys; text=open(sys.argv[1]).read(); ok="coreaudio_backend=fail_closed" in text and "physical_proof=0" in text and "backend '\''coreaudio'\'' unavailable" in text; sys.exit(0 if ok else 1)' "$COREAUDIO_FAIL_LOG"

echo "PASS: VLC2SS renderer control smoke"
echo "Initial telemetry: $TELEMETRY_EQUAL"
echo "Auto telemetry: $TELEMETRY_AUTO"
echo "Control get: $CONTROL_GET"
echo "Control set equal mono: $CONTROL_SET"
echo "Control production probe: $CONTROL_PROBE"
echo "Control monitor probe: $CONTROL_MONITOR_PROBE"
echo "Control route test: $CONTROL_ROUTE"
echo "Control backend diagnostics: $CONTROL_BACKEND_DIAGNOSTICS"
echo "Control reload profile: $CONTROL_RELOAD"
echo "Control restart: $CONTROL_RESTART"
echo "CoreAudio fail-closed log: $COREAUDIO_FAIL_LOG"
echo "Active profile: $ACTIVE_PROFILE"
echo "Log: $LOG"
echo "Build log: $BUILD_LOG"
