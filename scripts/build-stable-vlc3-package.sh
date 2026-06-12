#!/usr/bin/env bash
set -euo pipefail

usage()
{
    cat << EOF
usage: $0 --source /path/to/vlc-3.0.23 [options]

Build a stable VLC 3.0.23-compatible VLC2SS app-overlay package and run local
null/file smokes through the matching stable VLC app.

Options:
  --source DIR       Stable VLC 3.0.23 source tree. Required.
  --vlc-app APP     Matching VLC.app path. Default: /Applications/VLC.app
  --stage-dir DIR   Package stage root. Default: build/vlc2ss-stable-package
  --work-dir DIR    Temporary build root. Default: build/vlc2ss-stable-package-work
  --archive PATH    Archive path. Default: build/vlc2ss-stable-package.tar.gz
  --cache-gen PATH  Matching vlc-cache-gen. If omitted, common app paths are checked.
  --require-cache   Fail if a matching vlc-cache-gen is not available.
  --no-archive      Do not write a tar.gz archive.
  --no-smoke        Build and stage only; skip null/file package smokes.
EOF
}

fail()
{
    printf 'stable_package_error=%s\n' "$1" >&2
    exit "${2:-1}"
}

run_vlc_smoke()
{
    local log=$1
    shift
    local old_pwd=$PWD

    cd "$SMOKE_DIR"
    set +e
    VLC_PLUGIN_PATH="$PLUGIN_STAGE" \
    VLC_DATA_PATH="$SHARE_STAGE" \
    "$VLC_BIN" "$@" > "$log" 2>&1
    local rc=$?
    cd "$old_pwd"
    set -e

    case "$rc" in
        0|1) ;;
        *) fail "VLC smoke exited with status $rc; see $log" ;;
    esac
}

run_vlc_smoke_bounded()
{
    local log=$1
    local seconds=$2
    shift 2
    local old_pwd=$PWD

    cd "$SMOKE_DIR"
    set +e
    VLC_PLUGIN_PATH="$PLUGIN_STAGE" \
    VLC_DATA_PATH="$SHARE_STAGE" \
    "$VLC_BIN" "$@" > "$log" 2>&1 &
    local pid=$!
    cd "$old_pwd"
    local elapsed=0
    while kill -0 "$pid" 2>/dev/null && [ "$elapsed" -lt "$seconds" ]; do
        sleep 1
        elapsed=$((elapsed + 1))
    done

    if kill -0 "$pid" 2>/dev/null; then
        kill "$pid" 2>/dev/null || true
        wait "$pid" >/dev/null 2>&1 || true
        set -e
        return 0
    fi

    wait "$pid"
    local rc=$?
    set -e

    case "$rc" in
        0|1) ;;
        *) fail "bounded VLC smoke exited before ${seconds}s with status $rc; see $log" ;;
    esac
}

ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
SOURCE=${VLC2SS_STABLE_VLC_SOURCE:-}
VLC_APP=${VLC2SS_STABLE_VLC_APP:-/Applications/VLC.app}
STAGE_DIR=${VLC2SS_STABLE_PACKAGE_STAGE:-"$ROOT/build/vlc2ss-stable-package"}
WORK_DIR=${VLC2SS_STABLE_PACKAGE_WORK:-"$ROOT/build/vlc2ss-stable-package-work"}
ARCHIVE=${VLC2SS_STABLE_PACKAGE_ARCHIVE:-"$ROOT/build/vlc2ss-stable-package.tar.gz"}
CACHE_GEN=${VLC2SS_STABLE_VLC_CACHE_GEN:-}
REQUIRE_CACHE=0
MAKE_ARCHIVE=1
RUN_SMOKE=1

while [ $# -gt 0 ]; do
    case "$1" in
        --source)
            [ $# -ge 2 ] || fail "--source requires a path" 2
            SOURCE=$2
            shift 2
            ;;
        --vlc-app)
            [ $# -ge 2 ] || fail "--vlc-app requires a path" 2
            VLC_APP=$2
            shift 2
            ;;
        --stage-dir)
            [ $# -ge 2 ] || fail "--stage-dir requires a path" 2
            STAGE_DIR=$2
            shift 2
            ;;
        --work-dir)
            [ $# -ge 2 ] || fail "--work-dir requires a path" 2
            WORK_DIR=$2
            shift 2
            ;;
        --archive)
            [ $# -ge 2 ] || fail "--archive requires a path" 2
            ARCHIVE=$2
            MAKE_ARCHIVE=1
            shift 2
            ;;
        --cache-gen)
            [ $# -ge 2 ] || fail "--cache-gen requires a path" 2
            CACHE_GEN=$2
            shift 2
            ;;
        --require-cache)
            REQUIRE_CACHE=1
            shift
            ;;
        --no-archive)
            MAKE_ARCHIVE=0
            shift
            ;;
        --no-smoke)
            RUN_SMOKE=0
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            usage >&2
            exit 2
            ;;
    esac
done

[ -n "$SOURCE" ] || fail "stable VLC source path is required" 2
[ -d "$SOURCE" ] || fail "stable VLC source does not exist: $SOURCE"
[ -d "$VLC_APP" ] || fail "VLC app does not exist: $VLC_APP"

SOURCE_ABS=$(cd "$SOURCE" && pwd -P)
VLC_APP_ABS=$(cd "$VLC_APP" && pwd -P)
VLC_MACOS="$VLC_APP_ABS/Contents/MacOS"
VLC_BIN="$VLC_MACOS/VLC"
[ -x "$VLC_BIN" ] || fail "VLC binary is not executable: $VLC_BIN"

"$ROOT/scripts/verify-stable-vlc-baseline.sh" \
    --require-source \
    --require-pristine-app \
    --source "$SOURCE_ABS" \
    --app "$VLC_APP_ABS" >/dev/null

VERSION_MAJOR=$(sed -n 's/^VERSION_MAJOR=\([0-9][0-9]*\).*/\1/p' "$SOURCE_ABS/configure.ac" | head -n 1)
VERSION_MINOR=$(sed -n 's/^VERSION_MINOR=\([0-9][0-9]*\).*/\1/p' "$SOURCE_ABS/configure.ac" | head -n 1)
VERSION_REVISION=$(sed -n 's/^VERSION_REVISION=\([0-9][0-9]*\).*/\1/p' "$SOURCE_ABS/configure.ac" | head -n 1)
[ -n "$VERSION_MAJOR" ] || fail "could not read VERSION_MAJOR"
[ -n "$VERSION_MINOR" ] || fail "could not read VERSION_MINOR"
[ -n "$VERSION_REVISION" ] || fail "could not read VERSION_REVISION"

case "$VERSION_MAJOR.$VERSION_MINOR.$VERSION_REVISION" in
    3.0.23) ;;
    *) fail "unexpected stable VLC source version: $VERSION_MAJOR.$VERSION_MINOR.$VERSION_REVISION" ;;
esac

PLUGIN_STAGE="$STAGE_DIR/VLC.app/Contents/MacOS/plugins"
BIN_STAGE="$STAGE_DIR/VLC.app/Contents/MacOS/bin"
SHARE_STAGE="$STAGE_DIR/VLC.app/Contents/MacOS/share"
RENDERER_STAGE="$SHARE_STAGE/vlc2ss/renderers"
LUA_STAGE="$SHARE_STAGE/lua/extensions"
SMOKE_DIR="$WORK_DIR/smoke"
HEADER_STAGE="$WORK_DIR/vlc-source"
PLUGIN_OUT="$PLUGIN_STAGE/libvlc2ss_plugin.dylib"
TELEMETRY_OUT="$BIN_STAGE/vlc2ss-telemetry-dump"
MANIFEST="$STAGE_DIR/VLC2SS-STABLE-PACKAGE-MANIFEST.txt"

rm -rf "$WORK_DIR" "$STAGE_DIR"
mkdir -p "$HEADER_STAGE/include/vlc" \
         "$PLUGIN_STAGE" \
         "$BIN_STAGE" \
         "$RENDERER_STAGE" \
         "$LUA_STAGE" \
         "$SMOKE_DIR"

cp -R "$SOURCE_ABS/include/." "$HEADER_STAGE/include/"
sed -e "s/@VERSION_MAJOR@/$VERSION_MAJOR/g" \
    -e "s/@VERSION_MINOR@/$VERSION_MINOR/g" \
    -e "s/@VERSION_REVISION@/$VERSION_REVISION/g" \
    "$SOURCE_ABS/include/vlc/libvlc_version.h.in" \
    > "$HEADER_STAGE/include/vlc/libvlc_version.h"

COMMON_FLAGS=(
    -std=gnu11
    -D_DARWIN_C_SOURCE
    -DMODULE_NAME=vlc2ss
    -DMODULE_STRING=\"vlc2ss\"
    -D__PLUGIN__
    '-DN_(x)=x'
    -I"$HEADER_STAGE/include"
    -I"$ROOT/modules"
    -I"$ROOT"
)

PLUGIN_SOURCES=(
    "$ROOT/modules/audio_output/vlc2ss.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_active_profile.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_config.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_coreaudio_probe.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_coreaudio_writer.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_renderer.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_renderer_loader.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_route_test.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_backend.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_backend_coreaudio.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_backend_file.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_backend_null.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_control_server.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_level_telemetry.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_meter_source.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_monitor_backend.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_monitor_downmix.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_spsc_ring.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_channelmap.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_vlc_layout.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_kernel_hash.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_kernel_package.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_kernel_vlc_layout.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_timing.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_pcm.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_bass.c"
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_log.c"
)

printf 'stable_package_build=plugin\n'
clang "${COMMON_FLAGS[@]}" \
    -bundle \
    -undefined dynamic_lookup \
    -framework CoreAudio \
    -framework CoreFoundation \
    "${PLUGIN_SOURCES[@]}" \
    -o "$PLUGIN_OUT"

if ! nm "$PLUGIN_OUT" | grep -q '_vlc_entry__3_0_0f'; then
    fail "built plugin does not expose the VLC 3 module entry point"
fi
if nm "$PLUGIN_OUT" | grep -q '_vlc_entry__4'; then
    fail "built plugin exposes a deprecated VLC 4 module entry point"
fi
UNRESOLVED_VLC2SS=$(nm -m "$PLUGIN_OUT" | awk '/\(undefined\) external _vlc2ss_/ { print }')
if [ -n "$UNRESOLVED_VLC2SS" ]; then
    printf '%s\n' "$UNRESOLVED_VLC2SS" >&2
    fail "stable plugin has unresolved internal vlc2ss symbols"
fi

printf 'stable_package_build=telemetry_helper\n'
clang -std=gnu11 \
    -I"$ROOT/modules/audio_output/vlc2ss" \
    "$ROOT/bin/vlc2ss-telemetry-dump.c" \
    "$ROOT/modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c" \
    -o "$TELEMETRY_OUT"

rsync -a --delete "$ROOT/modules/audio_output/vlc2ss/renderers/" "$RENDERER_STAGE/"
cp "$ROOT/share/lua/extensions/VLC2SS.lua" "$LUA_STAGE/VLC2SS.lua"

if [ -z "$CACHE_GEN" ]; then
    for candidate in \
        "$VLC_MACOS/bin/vlc-cache-gen" \
        "$VLC_MACOS/libexec/vlc/vlc-cache-gen" \
        "$VLC_MACOS/vlc-cache-gen"
    do
        if [ -x "$candidate" ]; then
            CACHE_GEN=$candidate
            break
        fi
    done
fi

CACHE_STATUS=skipped_missing_vlc_cache_gen
if [ -n "$CACHE_GEN" ]; then
    [ -x "$CACHE_GEN" ] || fail "vlc-cache-gen is not executable: $CACHE_GEN"
    printf 'stable_package_cache_gen=%s\n' "$CACHE_GEN"
    VLC_LIB_PATH="$VLC_MACOS/lib" "$CACHE_GEN" "$PLUGIN_STAGE"
    [ -f "$PLUGIN_STAGE/plugins.dat" ] || fail "vlc-cache-gen did not write plugins.dat"
    CACHE_STATUS=generated
elif [ "$REQUIRE_CACHE" -eq 1 ]; then
    fail "matching vlc-cache-gen is required but was not found"
else
    printf 'stable_package_cache_status=%s\n' "$CACHE_STATUS"
fi

PLUGIN_SHA=$(shasum -a 256 "$PLUGIN_OUT" | awk '{print $1}')
RENDERER_PROVENANCE_SHA=$(shasum -a 256 "$RENDERER_STAGE/PROVENANCE.md" | awk '{print $1}')
{
    printf 'vlc2ss stable package layout\n'
    printf 'stable_vlc_version=%s.%s.%s\n' "$VERSION_MAJOR" "$VERSION_MINOR" "$VERSION_REVISION"
    printf 'stable_vlc_source=%s\n' "$SOURCE_ABS"
    printf 'stable_vlc_app=%s\n' "$VLC_APP_ABS"
    printf 'plugin=%s\n' "VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib"
    printf 'plugin_sha256=%s\n' "$PLUGIN_SHA"
    printf 'plugin_entry=_vlc_entry__3_0_0f\n'
    printf 'renderer_pack=%s\n' "VLC.app/Contents/MacOS/share/vlc2ss/renderers"
    printf 'renderer_provenance_sha256=%s\n' "$RENDERER_PROVENANCE_SHA"
    printf 'lua_extension=%s\n' "VLC.app/Contents/MacOS/share/lua/extensions/VLC2SS.lua"
    printf 'telemetry_helper=%s\n' "VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump"
    printf 'gui_status=not_bundled; build with extras/vlc2ss/vlc2ssgui/Scripts/build-app-bundle.sh\n'
    printf 'cache_status=%s\n' "$CACHE_STATUS"
} > "$MANIFEST"

if [ "$RUN_SMOKE" -eq 1 ]; then
    NULL_FIXTURE="$SMOKE_DIR/seven_one_1s.wav"
    FIXTURE="$SMOKE_DIR/stereo_440_660_1s.wav"
    OUTPUT="$SMOKE_DIR/vlc2ss-rendered-f32-31ch.raw"
    "$ROOT/modules/audio_output/vlc2ss/tools/make_smoke_fixture.py" \
        "$NULL_FIXTURE" \
        --layout 7_1 \
        --seconds 1.0 \
        --sample-rate 48000 >/dev/null
    "$ROOT/modules/audio_output/vlc2ss/tools/make_smoke_fixture.py" \
        "$FIXTURE" \
        --seconds 1.0 \
        --sample-rate 48000 >/dev/null
    rm -f "$OUTPUT"

    printf 'stable_package_smoke=null\n'
    run_vlc_smoke_bounded "$SMOKE_DIR/null.log" 12 \
        -I dummy \
        --no-media-library \
        --no-auto-preparse \
        --no-audio-time-stretch \
        --play-and-exit \
        --aout=vlc2ss \
        --vlc2ss-output=null \
        --vlc2ss-renderer=auto \
        --vlc2ss-renderer-root="$RENDERER_STAGE" \
        "$NULL_FIXTURE"
    grep -q "VLC2SS audio output started" "$SMOKE_DIR/null.log" ||
        fail "null smoke did not start VLC2SS audio output"
    grep -q "monitor_route_state=preview-only" "$SMOKE_DIR/null.log" ||
        fail "null smoke did not stay in preview-only monitor state"
    grep -q "renderer=vlc_3f2m2r_lfe" "$SMOKE_DIR/null.log" ||
        fail "null smoke did not select the 7.1 VLC renderer"
    printf 'stable_package_null_smoke_seconds=%s\n' 12
    printf 'stable_package_null_smoke_fixture=%s\n' "$NULL_FIXTURE"

    printf 'stable_package_smoke=file\n'
    run_vlc_smoke_bounded "$SMOKE_DIR/file.log" 12 \
        -I dummy \
        --no-media-library \
        --no-auto-preparse \
        --no-audio-time-stretch \
        --play-and-exit \
        --aout=vlc2ss \
        --vlc2ss-output=file \
        --vlc2ss-output-file="$OUTPUT" \
        --vlc2ss-renderer=stereo_2_0 \
        --vlc2ss-renderer-root="$RENDERER_STAGE" \
        "$FIXTURE"
    [ -s "$OUTPUT" ] || fail "file smoke did not create rendered output"
    BYTES=$(wc -c < "$OUTPUT" | tr -d ' ')
    FRAME_BYTES=$((31 * 4))
    if [ $((BYTES % FRAME_BYTES)) -ne 0 ]; then
        fail "file smoke wrote $BYTES bytes; output is not 31-channel FL32 aligned"
    fi
    FRAMES=$((BYTES / FRAME_BYTES))
    if [ "$FRAMES" -lt 47900 ] || [ "$FRAMES" -gt 48100 ]; then
        fail "file smoke wrote $FRAMES frames; expected approximately 48000"
    fi
    printf 'stable_package_file_smoke_bytes=%s\n' "$BYTES"
    printf 'stable_package_file_smoke_frames=%s\n' "$FRAMES"
fi

if [ "$MAKE_ARCHIVE" -eq 1 ]; then
    mkdir -p "$(dirname "$ARCHIVE")"
    tar -czf "$ARCHIVE" -C "$STAGE_DIR" .
fi

printf 'stable_package_stage=%s\n' "$STAGE_DIR"
printf 'stable_package_manifest=%s\n' "$MANIFEST"
if [ "$MAKE_ARCHIVE" -eq 1 ]; then
    printf 'stable_package_archive=%s\n' "$ARCHIVE"
fi
printf 'stable_package_status=ok\n'
