#!/bin/sh
set -eu

usage()
{
    cat << EOF
usage: $0 [--app PATH] [--source PATH] [--expected-version VERSION] [--require-source] [--require-pristine-app]

Verify that deployment work targets the stable desktop VLC baseline.

Defaults:
  app:              /Applications/VLC.app
  expected version: 3.0.23

Environment overrides:
  VLC2SS_STABLE_VLC_APP
  VLC2SS_STABLE_VLC_SOURCE
  VLC2SS_STABLE_VLC_VERSION

The source check rejects this checkout's VLC 4.x development tree. Use
--require-source before packaging or install work so a missing stable source
tree fails closed.

Use --require-pristine-app for any workflow that executes a stable VLC app. It
fails if any VLC2SS payload is present inside Contents/MacOS. This intentionally
does not require `codesign --verify` success because the official VLC 3.0.23
macOS app can fail local code-sign verification on some macOS installs even
when copied directly from the official checksum-verified DMG.
EOF
}

fail()
{
    printf 'stable_vlc_error=%s\n' "$1" >&2
    exit "${2:-1}"
}

APP=${VLC2SS_STABLE_VLC_APP:-/Applications/VLC.app}
SOURCE=${VLC2SS_STABLE_VLC_SOURCE:-}
EXPECTED_VERSION=${VLC2SS_STABLE_VLC_VERSION:-3.0.23}
REQUIRE_SOURCE=0
REQUIRE_PRISTINE_APP=0

while [ $# -gt 0 ]; do
    case "$1" in
        --app)
            [ $# -ge 2 ] || fail "--app requires a path" 2
            APP=$2
            shift 2
            ;;
        --source)
            [ $# -ge 2 ] || fail "--source requires a path" 2
            SOURCE=$2
            shift 2
            ;;
        --expected-version)
            [ $# -ge 2 ] || fail "--expected-version requires a value" 2
            EXPECTED_VERSION=$2
            shift 2
            ;;
        --require-source)
            REQUIRE_SOURCE=1
            shift
            ;;
        --require-pristine-app)
            REQUIRE_PRISTINE_APP=1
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

read_app_version()
{
    /usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$1/Contents/Info.plist"
}

detect_source_version()
{
    source_dir=$1
    if [ -f "$source_dir/configure.ac" ]; then
        sed -n \
            -e 's/^AC_INIT(\[vlc\], \[\([^]]*\)\]).*/\1/p' \
            -e 's/^AC_INIT(vlc, \([^)]*\)).*/\1/p' \
            "$source_dir/configure.ac" | head -n 1
        return
    fi
    if [ -f "$source_dir/meson.build" ]; then
        sed -n "s/.*version: '\([^']*\)'.*/\1/p" "$source_dir/meson.build" | head -n 1
        return
    fi
}

printf 'stable_vlc_expected_version=%s\n' "$EXPECTED_VERSION"
printf 'stable_vlc_app=%s\n' "$APP"

if [ ! -d "$APP" ]; then
    fail "app bundle not found: $APP"
fi

APP_VERSION=$(read_app_version "$APP" 2>/dev/null || true)
if [ -z "$APP_VERSION" ]; then
    fail "could not read app version from $APP"
fi
printf 'stable_vlc_app_version=%s\n' "$APP_VERSION"

if [ "$APP_VERSION" != "$EXPECTED_VERSION" ]; then
    fail "app version $APP_VERSION does not match expected $EXPECTED_VERSION"
fi

if [ "$REQUIRE_PRISTINE_APP" -eq 1 ]; then
    PAYLOADS=$(find "$APP/Contents/MacOS" -iname '*vlc2ss*' -print 2>/dev/null | sed -n '1,5p')
    if [ -n "$PAYLOADS" ]; then
        printf '%s\n' "$PAYLOADS" >&2
        fail "app bundle contains VLC2SS payloads; restore a clean VLC app before continuing"
    fi
    printf 'stable_vlc_app_pristine=1\n'
fi

if [ -z "$SOURCE" ]; then
    printf 'stable_vlc_source=not_configured\n'
    printf 'stable_vlc_source_status=missing\n'
    printf 'stable_build_ready=0\n'
    if [ "$REQUIRE_SOURCE" -eq 1 ]; then
        fail "stable VLC source path is required for packaging/install work"
    fi
    exit 0
fi

if [ ! -d "$SOURCE" ]; then
    fail "source tree not found: $SOURCE"
fi

SOURCE_ABS=$(cd "$SOURCE" && pwd -P)
SOURCE_VERSION=$(detect_source_version "$SOURCE_ABS" || true)
if [ -z "$SOURCE_VERSION" ]; then
    fail "could not detect VLC source version in $SOURCE_ABS"
fi

printf 'stable_vlc_source=%s\n' "$SOURCE_ABS"
printf 'stable_vlc_source_version=%s\n' "$SOURCE_VERSION"

case "$SOURCE_VERSION" in
    4.*|*-dev)
        fail "source tree is deprecated for deployment: VLC $SOURCE_VERSION"
        ;;
esac

if [ "$SOURCE_VERSION" != "$EXPECTED_VERSION" ]; then
    fail "source version $SOURCE_VERSION does not match expected $EXPECTED_VERSION"
fi

printf 'stable_vlc_source_status=matched\n'
printf 'stable_build_ready=1\n'
