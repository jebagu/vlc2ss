#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
BUILD_DIR="${VLC2SS_BUILD_DIR:-$ROOT/build}"
case "$BUILD_DIR" in
    /*) ;;
    *) BUILD_DIR="$ROOT/$BUILD_DIR" ;;
esac
SMOKE_DIR="$BUILD_DIR/vlc2ss-5_1-smoke"
FIXTURE="$SMOKE_DIR/5_1_1s_float32.wav"
AUTO_FIXTURE="$SMOKE_DIR/5_1_middle_1s_float32.wav"
VALID_DIR="$SMOKE_DIR/valid-5_1"
AUTO_DIR="$SMOKE_DIR/auto-5_1-middle"
MISMATCH_DIR="$SMOKE_DIR/mismatch-7_1"
VALID_OUTPUT="$VALID_DIR/vlc2ss-rendered-f32-31ch.raw"
VALID_LOG="$VALID_DIR/vlc-5_1-file-backend.log"
AUTO_OUTPUT="$AUTO_DIR/vlc2ss-rendered-f32-31ch.raw"
AUTO_LOG="$AUTO_DIR/vlc-auto-5_1-middle-file-backend.log"
MISMATCH_OUTPUT="$MISMATCH_DIR/vlc2ss-rendered-f32-31ch.raw"
MISMATCH_LOG="$MISMATCH_DIR/vlc-5_1-as-7_1.log"
BUILD_LOG="$SMOKE_DIR/build.log"
RENDERER_ROOT="$ROOT/modules/audio_output/vlc2ss/renderers"
VALID_PROFILE="$VALID_DIR/active-profile-5_1.json"
AUTO_PROFILE="$AUTO_DIR/active-profile-auto.json"
MISMATCH_PROFILE="$MISMATCH_DIR/active-profile-7_1.json"

mkdir -p "$VALID_DIR" "$AUTO_DIR" "$MISMATCH_DIR"
: > "$BUILD_LOG"

if [ ! -f "$BUILD_DIR/build.ninja" ]; then
    if ! meson setup "$BUILD_DIR" >>"$BUILD_LOG" 2>&1; then
        echo "FAIL: meson setup failed" >&2
        echo "Build log: $BUILD_LOG" >&2
        exit 1
    fi
else
    if ! meson setup --reconfigure "$BUILD_DIR" >>"$BUILD_LOG" 2>&1; then
        echo "FAIL: meson reconfigure failed" >&2
        echo "Build log: $BUILD_LOG" >&2
        exit 1
    fi
fi

if ! meson compile -C "$BUILD_DIR" vlc2ss_plugin bin/vlc-static >>"$BUILD_LOG" 2>&1; then
    echo "FAIL: VLC2SS plugin build failed" >&2
    echo "Build log: $BUILD_LOG" >&2
    exit 1
fi

python3 "$SCRIPT_DIR/make_smoke_fixture.py" "$FIXTURE" \
    --layout 5_1 \
    --seconds 1.0 \
    --sample-rate 48000 >/dev/null

python3 "$SCRIPT_DIR/make_smoke_fixture.py" "$AUTO_FIXTURE" \
    --layout 5_1_middle \
    --seconds 1.0 \
    --sample-rate 48000 >/dev/null

rm -f "$VALID_OUTPUT" "$VALID_LOG" "$VALID_PROFILE"

cat > "$VALID_PROFILE" <<'JSON'
{
  "schema_version": 1,
  "renderer_id": "5_1",
  "renderer_mode": "auto",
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

(
    cd "$VALID_DIR"
    VLC2SS_ACTIVE_PROFILE_PATH="$VALID_PROFILE" \
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" "$BUILD_DIR/bin/vlc-static" \
        -I dummy \
        --no-auto-preparse \
        --no-audio-time-stretch \
        --play-and-exit \
        --aout=vlc2ss \
        --vlc2ss-output=file \
        --vlc2ss-renderer=5_1 \
        --vlc2ss-renderer-root="$RENDERER_ROOT" \
        "$FIXTURE" \
        >"$VALID_LOG" 2>&1
)

if [ ! -s "$VALID_OUTPUT" ]; then
    echo "FAIL: 5.1 rendered output was not created: $VALID_OUTPUT" >&2
    echo "Log: $VALID_LOG" >&2
    exit 1
fi

VALID_BYTES="$(wc -c < "$VALID_OUTPUT" | tr -d ' ')"
EXPECTED_BYTES="$((48000 * 31 * 4))"

if [ "$VALID_BYTES" -ne "$EXPECTED_BYTES" ]; then
    echo "FAIL: 5.1 rendered output size is $VALID_BYTES bytes, expected $EXPECTED_BYTES" >&2
    echo "Output: $VALID_OUTPUT" >&2
    echo "Log: $VALID_LOG" >&2
    exit 1
fi

rm -f "$AUTO_OUTPUT" "$AUTO_LOG" "$AUTO_PROFILE"

cat > "$AUTO_PROFILE" <<'JSON'
{
  "schema_version": 1,
  "renderer_id": "auto",
  "renderer_mode": "auto",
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

(
    cd "$AUTO_DIR"
    VLC2SS_ACTIVE_PROFILE_PATH="$AUTO_PROFILE" \
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" "$BUILD_DIR/bin/vlc-static" \
        -I dummy \
        --no-auto-preparse \
        --no-audio-time-stretch \
        --play-and-exit \
        --aout=vlc2ss \
        --vlc2ss-output=file \
        --vlc2ss-renderer=auto \
        --vlc2ss-renderer-root="$RENDERER_ROOT" \
        "$AUTO_FIXTURE" \
        >"$AUTO_LOG" 2>&1
)

if [ ! -s "$AUTO_OUTPUT" ]; then
    echo "FAIL: auto 5.1 middle rendered output was not created: $AUTO_OUTPUT" >&2
    echo "Log: $AUTO_LOG" >&2
    exit 1
fi

AUTO_BYTES="$(wc -c < "$AUTO_OUTPUT" | tr -d ' ')"

if [ "$AUTO_BYTES" -ne "$EXPECTED_BYTES" ]; then
    echo "FAIL: auto 5.1 middle rendered output size is $AUTO_BYTES bytes, expected $EXPECTED_BYTES" >&2
    echo "Output: $AUTO_OUTPUT" >&2
    echo "Log: $AUTO_LOG" >&2
    exit 1
fi

rm -f "$MISMATCH_OUTPUT" "$MISMATCH_LOG" "$MISMATCH_PROFILE"

cat > "$MISMATCH_PROFILE" <<'JSON'
{
  "schema_version": 1,
  "renderer_id": "7_1",
  "renderer_mode": "auto",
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

set +e
(
    cd "$MISMATCH_DIR"
    VLC2SS_ACTIVE_PROFILE_PATH="$MISMATCH_PROFILE" \
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" "$BUILD_DIR/bin/vlc-static" \
        -I dummy \
        --no-auto-preparse \
        --no-audio-time-stretch \
        --play-and-exit \
        --aout=vlc2ss \
        --vlc2ss-output=file \
        --vlc2ss-renderer=7_1 \
        --vlc2ss-renderer-root="$RENDERER_ROOT" \
        "$FIXTURE" \
        >"$MISMATCH_LOG" 2>&1
)
MISMATCH_STATUS="$?"
set -e

if [ -s "$MISMATCH_OUTPUT" ]; then
    echo "FAIL: mismatch run unexpectedly wrote rendered audio: $MISMATCH_OUTPUT" >&2
    echo "Log: $MISMATCH_LOG" >&2
    exit 1
fi

echo "PASS: VLC2SS 5.1 smoke"
echo "Fixture: $FIXTURE"
echo "5.1 rendered output: $VALID_OUTPUT"
echo "5.1 rendered bytes: $VALID_BYTES"
echo "5.1 log: $VALID_LOG"
echo "Auto 5.1 middle fixture: $AUTO_FIXTURE"
echo "Auto 5.1 middle rendered output: $AUTO_OUTPUT"
echo "Auto 5.1 middle rendered bytes: $AUTO_BYTES"
echo "Auto 5.1 middle log: $AUTO_LOG"
echo "Mismatch log: $MISMATCH_LOG"
echo "Mismatch VLC exit status: $MISMATCH_STATUS"
echo "Build log: $BUILD_LOG"
