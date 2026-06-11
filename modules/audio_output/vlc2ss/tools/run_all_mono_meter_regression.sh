#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
# Default is the deprecated VLC 4 development harness, retained only for
# historical regression coverage.
BUILD_DIR="${VLC2SS_BUILD_DIR:-$ROOT/build-v2}"
RESULT_ROOT="$BUILD_DIR/vlc2ss-all-mono-meter-regression"
RUN_ID="${VLC2SS_REGRESSION_RUN_ID:-$(date -u +%Y%m%dT%H%M%SZ)}"
RESULT_DIR="$RESULT_ROOT/$RUN_ID"
RUN_TMP="$RESULT_DIR/tmp"
FIXTURE_DIR="$RESULT_ROOT/fixtures"
ACTIVE_PROFILE="$RESULT_DIR/active-profile-equal-mono.json"
RUNS="${RUNS:-25}"
LONG_RUNS="${LONG_RUNS:-3}"
BACKENDS="${VLC2SS_REGRESSION_BACKENDS:-file,null}"
BUILD_LOG="$RESULT_DIR/build.log"
VERIFY="$SCRIPT_DIR/verify_all_mono_meter_regression.py"
FIXTURE_TOOL="$SCRIPT_DIR/make_smoke_fixture.py"
HEADLESS="$BUILD_DIR/bin/vlc2ss-headless-play"
TELEMETRY_DUMP="$BUILD_DIR/bin/vlc2ss-telemetry-dump"

IFS=',' read -r -a BACKEND_LIST <<< "$BACKENDS"

backend_enabled() {
    local needle="$1"
    local backend
    for backend in "${BACKEND_LIST[@]}"; do
        if [ "$backend" = "$needle" ]; then
            return 0
        fi
    done
    return 1
}

for backend in "${BACKEND_LIST[@]}"; do
    case "$backend" in
        file|null) ;;
        *)
            echo "FAIL: unsupported backend '$backend'; only file,null are allowed" >&2
            exit 2
            ;;
    esac
done

mkdir -p "$RESULT_DIR" "$FIXTURE_DIR"
rm -rf "$RUN_TMP"
mkdir -p "$RUN_TMP"
export TMPDIR="$RUN_TMP"

cat > "$RESULT_DIR/run-config.json" <<EOF
{
  "build_dir": "$BUILD_DIR",
  "result_dir": "$RESULT_DIR",
  "tmpdir": "$RUN_TMP",
  "runs": $RUNS,
  "long_runs": $LONG_RUNS,
  "backends": "$BACKENDS",
  "active_profile": "$ACTIVE_PROFILE",
  "renderer": "equal_mono_31",
  "allowed_outputs": ["file", "null"]
}
EOF

cat > "$ACTIVE_PROFILE" <<'EOF'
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
EOF

: > "$BUILD_LOG"
if ! meson compile -C "$BUILD_DIR" \
    vlc2ss_plugin dummy_plugin filesystem_plugin wav_plugin araw_plugin \
    bin/vlc-static vlc2ss-telemetry-dump vlc2ss-headless-play \
    >>"$BUILD_LOG" 2>&1; then
    echo "FAIL: VLC2SS regression build failed" >&2
    echo "Build log: $BUILD_LOG" >&2
    exit 1
fi

create_fixture() {
    local name="$1"
    local layout="$2"
    local seconds="$3"
    local path="$FIXTURE_DIR/$name.wav"

    python3 "$FIXTURE_TOOL" "$path" \
        --layout "$layout" \
        --seconds "$seconds" \
        --sample-rate 48000 >/dev/null
}

create_fixture "mono_440_10s" "mono" "10.0"
create_fixture "stereo_440_660_10s" "stereo" "10.0"
create_fixture "stereo_left_only_10s" "stereo_left_only" "10.0"
create_fixture "stereo_antiphase_10s" "stereo_antiphase" "10.0"
create_fixture "six_channel_weighted_10s" "six_weighted" "10.0"
create_fixture "stereo_440_660_60s" "stereo" "60.0"

cat > "$FIXTURE_DIR/fixtures.json" <<EOF
[
  {"name":"mono_440_10s","path":"$FIXTURE_DIR/mono_440_10s.wav","layout":"mono","kind":"mono","channels":1,"seconds":10.0},
  {"name":"stereo_440_660_10s","path":"$FIXTURE_DIR/stereo_440_660_10s.wav","layout":"stereo","kind":"stereo","channels":2,"seconds":10.0},
  {"name":"stereo_left_only_10s","path":"$FIXTURE_DIR/stereo_left_only_10s.wav","layout":"stereo_left_only","kind":"stereo_left_only","channels":2,"seconds":10.0},
  {"name":"stereo_antiphase_10s","path":"$FIXTURE_DIR/stereo_antiphase_10s.wav","layout":"stereo_antiphase","kind":"stereo_antiphase","channels":2,"seconds":10.0},
  {"name":"six_channel_weighted_10s","path":"$FIXTURE_DIR/six_channel_weighted_10s.wav","layout":"six_weighted","kind":"six_weighted","channels":6,"seconds":10.0},
  {"name":"stereo_440_660_60s","path":"$FIXTURE_DIR/stereo_440_660_60s.wav","layout":"stereo","kind":"stereo","channels":2,"seconds":60.0}
]
EOF

ITERATION_INDEX=0

run_iteration() {
    local fixture_name="$1"
    local fixture_kind="$2"
    local seconds="$3"
    local backend="$4"
    local run_label="$5"
    local min_active="$6"

    ITERATION_INDEX=$((ITERATION_INDEX + 1))
    local iteration
    iteration="$(printf 'iteration-%03d-%s-%s-%s' \
        "$ITERATION_INDEX" "$backend" "$fixture_name" "$run_label")"
    local iteration_dir="$RESULT_DIR/$iteration"
    local fixture="$FIXTURE_DIR/$fixture_name.wav"
    local raw="$iteration_dir/output.f32"
    local log="$iteration_dir/vlc.log"
    local telemetry="$iteration_dir/telemetry-samples.ndjson"
    local read_errors="$iteration_dir/telemetry-read-errors.log"
    local after_exit="$iteration_dir/telemetry-after-exit.json"
    local after_exit_errors="$iteration_dir/telemetry-after-exit-errors.log"
    local verify_log="$iteration_dir/verify.log"
    local summary="$iteration_dir/summary.json"

    mkdir -p "$iteration_dir"
    : > "$telemetry"
    : > "$read_errors"
    rm -f "$raw" "$log" "$after_exit" "$after_exit_errors" "$verify_log" "$summary"

    echo "RUN: $iteration"
    (
        cd "$iteration_dir"
        VLC2SS_HEADLESS_TIMEOUT_MS=120000 \
        VLC2SS_RENDERER_ROOT="$ROOT/modules/audio_output/vlc2ss/renderers" \
        VLC2SS_ACTIVE_PROFILE_PATH="$ACTIVE_PROFILE" \
        VLC_PLUGIN_PATH="$BUILD_DIR/modules" \
        "$HEADLESS" "$fixture" "$raw" "$backend" >"$log" 2>&1
    ) &
    local vlc_pid="$!"

    local tmp="$iteration_dir/telemetry.tmp"
    local err_tmp="$iteration_dir/telemetry.err.tmp"
    while kill -0 "$vlc_pid" 2>/dev/null; do
        if "$TELEMETRY_DUMP" --json --once >"$tmp" 2>"$err_tmp"; then
            cat "$tmp" >> "$telemetry"
        else
            {
                printf '%s\n' "--- telemetry read failed during $(date -u +%Y-%m-%dT%H:%M:%SZ) ---"
                if [ -s "$tmp" ]; then
                    cat "$tmp"
                fi
                if [ -s "$err_tmp" ]; then
                    cat "$err_tmp"
                fi
            } >> "$read_errors"
        fi
        sleep 0.05
    done
    rm -f "$tmp" "$err_tmp"

    local playback_status=0
    wait "$vlc_pid" || playback_status="$?"

    local provider
    provider="$(python3 -c 'import json,sys; print(next((d.get("provider_id","") for d in (json.loads(line) for line in open(sys.argv[1], encoding="utf-8") if line.strip()) if d.get("status") == "active" and d.get("provider_id")), ""))' "$telemetry" 2>/dev/null || true)"

    local after_exit_status=127
    if [ -n "$provider" ]; then
        set +e
        "$TELEMETRY_DUMP" --json --once --provider "$provider" \
            >"$after_exit" 2>"$after_exit_errors"
        after_exit_status="$?"
        set -e
    else
        printf '{"status":"no_provider","error":"no active provider observed"}\n' > "$after_exit"
        printf 'no active provider observed before playback exit\n' > "$after_exit_errors"
    fi

    set +e
    python3 "$VERIFY" \
        --fixture "$fixture" \
        --fixture-kind "$fixture_kind" \
        --raw "$raw" \
        --telemetry "$telemetry" \
        --backend "$backend" \
        --iteration "$iteration" \
        --log "$log" \
        --after-exit "$after_exit" \
        --after-exit-status "$after_exit_status" \
        --playback-status "$playback_status" \
        --min-active-samples "$min_active" \
        --summary "$summary" \
        --compress-raw-on-pass \
        >"$verify_log" 2>&1
    local verify_status="$?"
    set -e

    if [ "$verify_status" -ne 0 ]; then
        echo "FAIL: $iteration"
        echo "  Summary: $summary"
        echo "  Verify log: $verify_log"
    else
        echo "PASS: $iteration"
    fi
}

if backend_enabled "file"; then
    run_iteration "mono_440_10s" "mono" "10.0" "file" "matrix" 10
    run_iteration "stereo_440_660_10s" "stereo" "10.0" "file" "matrix" 10
    run_iteration "stereo_left_only_10s" "stereo_left_only" "10.0" "file" "matrix" 10
    run_iteration "stereo_antiphase_10s" "stereo_antiphase" "10.0" "file" "matrix" 10
    run_iteration "six_channel_weighted_10s" "six_weighted" "10.0" "file" "matrix" 10

    for ((run=1; run<=RUNS; run++)); do
        run_iteration "stereo_440_660_10s" "stereo" "10.0" "file" "repeat-$run" 10
    done

    for ((run=1; run<=LONG_RUNS; run++)); do
        run_iteration "stereo_440_660_60s" "stereo" "60.0" "file" "long-$run" 60
    done
fi

if backend_enabled "null"; then
    for ((run=1; run<=RUNS; run++)); do
        run_iteration "stereo_440_660_10s" "stereo" "10.0" "null" "repeat-$run" 10
    done
fi

set +e
python3 "$VERIFY" --aggregate "$RESULT_DIR"
AGGREGATE_STATUS="$?"
set -e

echo "Result directory: $RESULT_DIR"
echo "Summary JSON: $RESULT_DIR/summary.json"
echo "Summary Markdown: $RESULT_DIR/summary.md"
echo "Build log: $BUILD_LOG"

exit "$AGGREGATE_STATUS"
