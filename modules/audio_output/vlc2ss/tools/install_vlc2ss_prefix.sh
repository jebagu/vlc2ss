#!/bin/sh
set -eu

usage()
{
    cat << EOF
usage: $0 [--build-dir DIR] [--prefix DIR] [--destdir DIR] [--archive PATH] [--no-archive]

Build and install VLC2SS into a VLC-compatible prefix layout:

  <destdir><prefix>/bin/vlc
  <destdir><prefix>/bin/vlc2ss-telemetry-dump
  <destdir><prefix>/lib/libvlc*.dylib
  <destdir><prefix>/lib/vlc/plugins/libvlc2ss_plugin.dylib
  <destdir><prefix>/share/vlc/lua/extensions/VLC2SS.lua
  <destdir><prefix>/share/vlc/vlc2ss/renderers

This is the normal VLC plugin distribution shape: the plugin is installed
alongside the exact VLC/libvlc build it was compiled against.

Environment overrides:
  VLC2SS_BUILD_DIR
  VLC2SS_PREFIX
  VLC2SS_DESTDIR
  VLC2SS_ARCHIVE
  VLC2SS_ALLOW_DEPRECATED_VLC4_PREFIX_BUILD=1
EOF
}

ROOT=$(cd "$(dirname "$0")/../../../.." && pwd -P)
BUILD_DIR=${VLC2SS_BUILD_DIR:-"$ROOT/build-vlc2ss-prefix"}
PREFIX=${VLC2SS_PREFIX:-"/opt/vlc2ss"}
DESTDIR=${VLC2SS_DESTDIR:-"$ROOT/build/vlc2ss-stage"}
ARCHIVE=${VLC2SS_ARCHIVE:-"$ROOT/build/vlc2ss-prefix.tar.gz"}
MAKE_ARCHIVE=1

while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir)
            BUILD_DIR=$2
            shift 2
            ;;
        --prefix)
            PREFIX=$2
            shift 2
            ;;
        --destdir)
            DESTDIR=$2
            shift 2
            ;;
        --archive)
            ARCHIVE=$2
            MAKE_ARCHIVE=1
            shift 2
            ;;
        --no-archive)
            MAKE_ARCHIVE=0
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

info()
{
    printf '[vlc2ss-install] %s\n' "$1"
}

SOURCE_VERSION=$(sed -n "s/.*version: '\([^']*\)'.*/\1/p" "$ROOT/meson.build" | head -n 1)
ALLOW_DEPRECATED=${VLC2SS_ALLOW_DEPRECATED_VLC4_PREFIX_BUILD:-0}
case "$SOURCE_VERSION" in
    4.*|*-dev)
        if [ "$ALLOW_DEPRECATED" != "1" ]; then
            cat >&2 << EOF
This checkout is VLC $SOURCE_VERSION. VLC 4.x builds are deprecated for
install, packaging, distribution, and /Applications/VLC.app work.

Verify the stable deployment baseline first:

  scripts/verify-stable-vlc-baseline.sh --require-source --source /path/to/vlc-3.0.23

Set VLC2SS_ALLOW_DEPRECATED_VLC4_PREFIX_BUILD=1 only for local legacy
regression work that will not be installed or distributed.
EOF
            exit 1
        fi
        info "deprecated VLC $SOURCE_VERSION prefix build explicitly allowed for local regression only"
        ;;
esac

case "$PREFIX" in
    /*) ;;
    *)
        echo "prefix must be absolute: $PREFIX" >&2
        exit 2
        ;;
esac

if [ ! -d "$BUILD_DIR" ]; then
    info "configuring Meson build at $BUILD_DIR"
    meson setup "$BUILD_DIR" "$ROOT" \
        --prefix="$PREFIX" \
        -Dtests=disabled \
        -Dlua=disabled
else
    info "reconfiguring Meson build at $BUILD_DIR"
    meson setup --reconfigure "$BUILD_DIR" --prefix="$PREFIX"
fi

info "building VLC install image"
meson compile -C "$BUILD_DIR"

info "installing into staged prefix $DESTDIR$PREFIX"
DESTDIR="$DESTDIR" meson install -C "$BUILD_DIR" --no-rebuild

INSTALL_ROOT="$DESTDIR$PREFIX"
PLUGIN_DIR="$INSTALL_ROOT/lib/vlc/plugins"
DATA_DIR="$INSTALL_ROOT/share/vlc"
RENDERER_DIR="$DATA_DIR/vlc2ss/renderers"
EXTENSION_FILE="$DATA_DIR/lua/extensions/VLC2SS.lua"
TELEMETRY_HELPER="$INSTALL_ROOT/bin/vlc2ss-telemetry-dump"
CACHE_GEN="$INSTALL_ROOT/libexec/vlc/vlc-cache-gen"

if [ ! -f "$PLUGIN_DIR/libvlc2ss_plugin.dylib" ]; then
    echo "missing installed plugin: $PLUGIN_DIR/libvlc2ss_plugin.dylib" >&2
    exit 1
fi

if [ ! -d "$RENDERER_DIR" ]; then
    echo "missing installed renderer pack: $RENDERER_DIR" >&2
    exit 1
fi

if [ ! -f "$EXTENSION_FILE" ]; then
    echo "missing installed VLC2SS monitor extension: $EXTENSION_FILE" >&2
    exit 1
fi

if [ ! -x "$TELEMETRY_HELPER" ]; then
    echo "missing installed telemetry helper: $TELEMETRY_HELPER" >&2
    exit 1
fi

if [ -x "$CACHE_GEN" ]; then
    info "generating VLC plugin cache"
    VLC_LIB_PATH="$INSTALL_ROOT/lib" "$CACHE_GEN" "$PLUGIN_DIR"
else
    info "vlc-cache-gen not found at $CACHE_GEN; plugin cache generation skipped"
fi

if [ "$MAKE_ARCHIVE" -eq 1 ]; then
    info "writing archive $ARCHIVE"
    mkdir -p "$(dirname "$ARCHIVE")"
    tar -czf "$ARCHIVE" -C "$DESTDIR" ".$PREFIX"
fi

cat << EOF

Installed VLC2SS-compatible VLC prefix:
  $INSTALL_ROOT

Plugin:
  $PLUGIN_DIR/libvlc2ss_plugin.dylib

Renderer pack:
  $RENDERER_DIR

VLC monitor extension:
  $EXTENSION_FILE

Telemetry helper:
  $TELEMETRY_HELPER

Run with:
  DYLD_LIBRARY_PATH="$INSTALL_ROOT/lib" \\
  VLC_LIB_PATH="$INSTALL_ROOT/lib" \\
  VLC_PLUGIN_PATH="$PLUGIN_DIR" \\
  VLC_DATA_PATH="$DATA_DIR" \\
    "$INSTALL_ROOT/bin/vlc" --aout=vlc2ss --vlc2ss-output=null /path/to/media

EOF

if [ "$MAKE_ARCHIVE" -eq 1 ]; then
    cat << EOF

Archive:
  $ARCHIVE
EOF
fi
