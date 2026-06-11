#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
BUILD_DIR="${VLC2SS_BUILD_DIR:-$ROOT/build}"
SMOKE_DIR="$BUILD_DIR/vlc2ss-first-smoke"
FIXTURE="$SMOKE_DIR/stereo_440_660_1s.wav"
OUTPUT="$SMOKE_DIR/vlc2ss-rendered-f32-31ch.raw"
LOG="$SMOKE_DIR/vlc-vlc2ss-file-backend.log"
BUILD_LOG="$SMOKE_DIR/build.log"
RENDERER_ROOT="$ROOT/modules/audio_output/vlc2ss/renderers"

mkdir -p "$SMOKE_DIR"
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

python3 "$SCRIPT_DIR/make_smoke_fixture.py" "$FIXTURE" --seconds 1.0 --sample-rate 48000 >/dev/null

rm -f "$OUTPUT" "$LOG"

(
    cd "$SMOKE_DIR"
    VLC_PLUGIN_PATH="$BUILD_DIR/modules" "$BUILD_DIR/bin/vlc-static" \
        -I dummy \
        --no-auto-preparse \
        --no-audio-time-stretch \
        --play-and-exit \
        --aout=vlc2ss \
        --vlc2ss-output=file \
        --vlc2ss-renderer=stereo_2_0 \
        --vlc2ss-renderer-root="$RENDERER_ROOT" \
        "$FIXTURE" \
        >"$LOG" 2>&1
)

if [ ! -s "$OUTPUT" ]; then
    echo "FAIL: rendered output was not created: $OUTPUT" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

BYTES="$(wc -c < "$OUTPUT" | tr -d ' ')"
EXPECTED_BYTES="$((48000 * 31 * 4))"

if [ "$BYTES" -ne "$EXPECTED_BYTES" ]; then
    echo "FAIL: rendered output size is $BYTES bytes, expected $EXPECTED_BYTES" >&2
    echo "Output: $OUTPUT" >&2
    echo "Log: $LOG" >&2
    exit 1
fi

echo "PASS: VLC2SS first smoke"
echo "Fixture: $FIXTURE"
echo "Rendered output: $OUTPUT"
echo "Rendered bytes: $BYTES"
echo "Log: $LOG"
echo "Build log: $BUILD_LOG"
