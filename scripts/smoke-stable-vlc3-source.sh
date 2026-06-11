#!/bin/sh
set -eu

usage()
{
    cat << EOF
usage: $0 --source /path/to/vlc-3.0.23 [--work-dir DIR]

Run a source-level VLC2SS compile smoke against a stable VLC 3.0.23 source
tree. This does not build a VLC app bundle; it verifies that VLC2SS module
sources compile against the stable VLC 3 headers/API.
EOF
}

fail()
{
    printf 'stable_vlc3_smoke_error=%s\n' "$1" >&2
    exit "${2:-1}"
}

SOURCE=${VLC2SS_STABLE_VLC_SOURCE:-}
WORK_DIR=${VLC2SS_STABLE_VLC_WORK_DIR:-/private/tmp/vlc2ss-stable-vlc3-smoke}

while [ $# -gt 0 ]; do
    case "$1" in
        --source)
            [ $# -ge 2 ] || fail "--source requires a path" 2
            SOURCE=$2
            shift 2
            ;;
        --work-dir)
            [ $# -ge 2 ] || fail "--work-dir requires a path" 2
            WORK_DIR=$2
            shift 2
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

ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
SOURCE_ABS=$(cd "$SOURCE" && pwd -P)
scripts/verify-stable-vlc-baseline.sh --require-source --source "$SOURCE_ABS" >/dev/null

VERSION_MAJOR=$(sed -n 's/^VERSION_MAJOR=\([0-9][0-9]*\).*/\1/p' "$SOURCE_ABS/configure.ac" | head -n 1)
VERSION_MINOR=$(sed -n 's/^VERSION_MINOR=\([0-9][0-9]*\).*/\1/p' "$SOURCE_ABS/configure.ac" | head -n 1)
VERSION_REVISION=$(sed -n 's/^VERSION_REVISION=\([0-9][0-9]*\).*/\1/p' "$SOURCE_ABS/configure.ac" | head -n 1)
[ -n "$VERSION_MAJOR" ] || fail "could not read VERSION_MAJOR"
[ -n "$VERSION_MINOR" ] || fail "could not read VERSION_MINOR"
[ -n "$VERSION_REVISION" ] || fail "could not read VERSION_REVISION"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR/vlc-source/include/vlc" \
         "$WORK_DIR/vlc-source/bin" \
         "$WORK_DIR/vlc-source/modules/audio_output"
cp -R "$SOURCE_ABS/include/." "$WORK_DIR/vlc-source/include/"
sed -e "s/@VERSION_MAJOR@/$VERSION_MAJOR/g" \
    -e "s/@VERSION_MINOR@/$VERSION_MINOR/g" \
    -e "s/@VERSION_REVISION@/$VERSION_REVISION/g" \
    "$SOURCE_ABS/include/vlc/libvlc_version.h.in" \
    > "$WORK_DIR/vlc-source/include/vlc/libvlc_version.h"
cp "$ROOT/modules/audio_output/vlc2ss.c" \
   "$WORK_DIR/vlc-source/modules/audio_output/vlc2ss.c"
cp -R "$ROOT/modules/audio_output/vlc2ss" \
      "$WORK_DIR/vlc-source/modules/audio_output/vlc2ss"
cp "$ROOT/bin/vlc2ss-telemetry-dump.c" \
   "$WORK_DIR/vlc-source/bin/vlc2ss-telemetry-dump.c"
cp "$ROOT/bin/vlc2ss-headless-play.c" \
   "$WORK_DIR/vlc-source/bin/vlc2ss-headless-play.c"

BUILD_DIR="$WORK_DIR/objects"
mkdir -p "$BUILD_DIR"

COMMON_FLAGS="-std=gnu11 -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -DMODULE_NAME=vlc2ss -DMODULE_STRING=\"vlc2ss\" -D__PLUGIN__ -DN_(x)=x -I$WORK_DIR/vlc-source/include -I$WORK_DIR/vlc-source/modules -I$WORK_DIR/vlc-source"
if [ "$(uname -s)" = "Darwin" ]; then
    COMMON_FLAGS="$COMMON_FLAGS -D_DARWIN_C_SOURCE"
fi

printf 'stable_vlc3_source=%s\n' "$SOURCE_ABS"
printf 'stable_vlc3_work_dir=%s\n' "$WORK_DIR"
printf 'stable_vlc3_version=%s.%s.%s\n' "$VERSION_MAJOR" "$VERSION_MINOR" "$VERSION_REVISION"

find "$WORK_DIR/vlc-source/modules/audio_output" \
    \( -path '*/renderers/*' -o -path '*/tools/*' \) -prune -o \
    -name '*.c' -print | sort > "$WORK_DIR/sources.txt"
printf '%s\n' \
    "$WORK_DIR/vlc-source/bin/vlc2ss-telemetry-dump.c" \
    "$WORK_DIR/vlc-source/bin/vlc2ss-headless-play.c" \
    >> "$WORK_DIR/sources.txt"

while IFS= read -r source_file; do
    rel=${source_file#"$WORK_DIR/vlc-source/"}
    obj="$BUILD_DIR/$(printf '%s' "$rel" | tr '/.' '__').o"
    printf 'stable_vlc3_compile=%s\n' "$rel"
    clang $COMMON_FLAGS -c "$source_file" -o "$obj"
done < "$WORK_DIR/sources.txt"

printf 'stable_vlc3_compile_status=ok\n'
