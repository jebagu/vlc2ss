#!/usr/bin/env bash
set -euo pipefail

usage()
{
    cat << EOF
usage: $0 [options]

Run VLC crash-repro lanes against the stable VLC 3 VLC2SS overlay without
modifying /Applications/VLC.app. Evidence is written to a timestamped directory.

Options:
  --duration SECONDS   Max seconds per bounded lane. Default: 12.
  --media PATH         Add a user media file lane. May be repeated.
  --no-default-media   Do not auto-add known local Dropbox media lanes.
  --out DIR            Evidence directory. Default: /tmp/vlc2ss-crash-matrix-<timestamp>.
  --vlc-app APP        VLC.app to launch. Default: /Applications/VLC.app.
  --stage-dir DIR      Stable package stage root. Default: build/vlc2ss-stable-package.
  -h, --help           Show this help.
EOF
}

fail()
{
    printf 'crash_matrix_error=%s\n' "$1" >&2
    exit "${2:-1}"
}

ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
DURATION=12
VLC_APP=${VLC2SS_STABLE_VLC_APP:-/Applications/VLC.app}
STAGE_DIR=${VLC2SS_STABLE_PACKAGE_STAGE:-"$ROOT/build/vlc2ss-stable-package"}
OUT_DIR=
MEDIA_FILES=()
ADD_DEFAULT_MEDIA=1

while [ $# -gt 0 ]; do
    case "$1" in
        --duration)
            [ $# -ge 2 ] || fail "--duration requires seconds" 2
            DURATION=$2
            shift 2
            ;;
        --media)
            [ $# -ge 2 ] || fail "--media requires a path" 2
            MEDIA_FILES+=("$2")
            shift 2
            ;;
        --no-default-media)
            ADD_DEFAULT_MEDIA=0
            shift
            ;;
        --out)
            [ $# -ge 2 ] || fail "--out requires a path" 2
            OUT_DIR=$2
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

[[ "$DURATION" =~ ^[0-9]+$ ]] || fail "--duration must be an integer" 2
[ "$DURATION" -ge 3 ] || fail "--duration must be at least 3 seconds" 2

VLC_APP_ABS=$(cd "$VLC_APP" && pwd -P)
VLC_BIN="$VLC_APP_ABS/Contents/MacOS/VLC"
[ -x "$VLC_BIN" ] || fail "VLC binary is not executable: $VLC_BIN"

STAGE_ABS=$(cd "$STAGE_DIR" && pwd -P)
PLUGIN_STAGE="$STAGE_ABS/VLC.app/Contents/MacOS/plugins"
SHARE_STAGE="$STAGE_ABS/VLC.app/Contents/MacOS/share"
HELPER="$STAGE_ABS/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump"
[ -d "$PLUGIN_STAGE" ] || fail "plugin stage missing: $PLUGIN_STAGE"
[ -d "$SHARE_STAGE" ] || fail "share stage missing: $SHARE_STAGE"

if [ -z "${OUT_DIR:-}" ]; then
    OUT_DIR="/tmp/vlc2ss-crash-matrix-$(date +%Y%m%d-%H%M%S)"
fi
mkdir -p "$OUT_DIR"/{cases,crashes,media}
OUT_DIR=$(cd "$OUT_DIR" && pwd -P)
START_MARKER="$OUT_DIR/.matrix-start"
touch "$START_MARKER"

FIXTURE_TOOL="$ROOT/modules/audio_output/vlc2ss/tools/make_smoke_fixture.py"
[ -x "$FIXTURE_TOOL" ] || fail "fixture tool is not executable: $FIXTURE_TOOL"
STEREO_FIXTURE="$OUT_DIR/media/stereo_4s.wav"
SEVEN_ONE_FIXTURE="$OUT_DIR/media/seven_one_4s.wav"
"$FIXTURE_TOOL" "$STEREO_FIXTURE" --layout stereo --seconds 4
"$FIXTURE_TOOL" "$SEVEN_ONE_FIXTURE" --layout 7_1 --seconds 4

if [ "$ADD_DEFAULT_MEDIA" -eq 1 ]; then
    DEFAULT_MEDIA=(
        "/Users/jeremyguillory/Dropbox/Spatial Muisc/VOCAL MUSIC OF THE WORLD audio.flac"
        "/Users/jeremyguillory/Dropbox/Spatial Muisc/Hans Zimmer - Live in Prague (2017) [FLAC - 7.1]/01 - (Opening Medley) Driving (Driving Miss Daisy).flac"
    )
    for candidate in "${DEFAULT_MEDIA[@]}"; do
        if [ -f "$candidate" ]; then
            MEDIA_FILES+=("$candidate")
        fi
    done
fi

write_common_state()
{
    {
        printf 'root=%s\n' "$ROOT"
        printf 'vlc_app=%s\n' "$VLC_APP_ABS"
        printf 'vlc_bin=%s\n' "$VLC_BIN"
        printf 'stage=%s\n' "$STAGE_ABS"
        printf 'plugin_stage=%s\n' "$PLUGIN_STAGE"
        printf 'share_stage=%s\n' "$SHARE_STAGE"
        printf 'helper=%s\n' "$HELPER"
        printf 'duration=%s\n' "$DURATION"
        printf 'vlc_version='
        "$VLC_BIN" --version 2>/dev/null | head -n 1 || true
        printf 'persisted_aout='
        rg -n '^[[:space:]]*aout=' "$HOME/Library/Preferences/org.videolan.vlc/vlcrc" 2>/dev/null || true
    } > "$OUT_DIR/matrix-env.txt"
    {
        printf 'Fixtures:\n'
        printf '  stereo=%s\n' "$STEREO_FIXTURE"
        printf '  seven_one=%s\n' "$SEVEN_ONE_FIXTURE"
        printf 'User media lanes:\n'
        if [ "${#MEDIA_FILES[@]}" -eq 0 ]; then
            printf '  none\n'
        else
            local item
            for item in "${MEDIA_FILES[@]}"; do
                printf '  %s\n' "$item"
            done
        fi
    } > "$OUT_DIR/media.txt"
}

copy_new_crashes()
{
    local dest=$1
    mkdir -p "$dest"
    find "$HOME/Library/Logs/DiagnosticReports" \
        -maxdepth 1 \
        -type f \
        \( -name 'VLC*.ips' -o -name 'VLC*.crash' \) \
        -newer "$START_MARKER" \
        -print 2>/dev/null | sort > "$dest/crash-report-paths.txt" || true
    while IFS= read -r report; do
        [ -f "$report" ] || continue
        cp "$report" "$dest/" 2>/dev/null || true
    done < "$dest/crash-report-paths.txt"
}

capture_telemetry()
{
    local dest=$1
    local phase=$2
    if [ -x "$HELPER" ]; then
        "$HELPER" --once --json > "$dest/telemetry-$phase.json" 2> "$dest/telemetry-$phase.err" || true
    else
        printf 'helper_missing=%s\n' "$HELPER" > "$dest/telemetry-$phase.err"
    fi
}

run_case()
{
    local label=$1
    local env_mode=$2
    shift 2
    local case_dir="$OUT_DIR/cases/$label"
    mkdir -p "$case_dir"
    local start_log_time
    start_log_time=$(date '+%Y-%m-%d %H:%M:%S')
    {
        printf 'label=%s\n' "$label"
        printf 'env_mode=%s\n' "$env_mode"
        printf 'started_at=%s\n' "$start_log_time"
        printf 'command='
        printf '%q ' "$VLC_BIN" "$@"
        printf '\n'
    } > "$case_dir/case.txt"

    capture_telemetry "$case_dir" before

    set +e
    if [ "$env_mode" = "overlay" ]; then
        VLC_PLUGIN_PATH="$PLUGIN_STAGE" \
        VLC_DATA_PATH="$SHARE_STAGE" \
        "$VLC_BIN" "$@" > "$case_dir/vlc.log" 2>&1 &
    else
        "$VLC_BIN" "$@" > "$case_dir/vlc.log" 2>&1 &
    fi
    local pid=$!
    set -e
    printf 'pid=%s\n' "$pid" >> "$case_dir/case.txt"

    local elapsed=0
    local status=running
    local rc=0
    while [ "$elapsed" -lt "$DURATION" ]; do
        if ! kill -0 "$pid" 2>/dev/null; then
            set +e
            wait "$pid"
            rc=$?
            set -e
            status=exited
            break
        fi
        sleep 1
        elapsed=$((elapsed + 1))
    done

    if [ "$status" = "running" ]; then
        status=alive_killed_after_duration
        ps -p "$pid" -o pid,ppid,stat,command > "$case_dir/ps-before-kill.txt" 2>&1 || true
        kill "$pid" 2>/dev/null || true
        set +e
        wait "$pid"
        rc=$?
        set -e
    fi

    local end_log_time
    end_log_time=$(date '+%Y-%m-%d %H:%M:%S')
    {
        printf 'ended_at=%s\n' "$end_log_time"
        printf 'status=%s\n' "$status"
        printf 'exit_code=%s\n' "$rc"
    } >> "$case_dir/case.txt"
    capture_telemetry "$case_dir" after
    copy_new_crashes "$case_dir/crashes"
    log show \
        --style compact \
        --start "$start_log_time" \
        --end "$end_log_time" \
        --predicate 'process == "VLC" || process == "crash_report_sender" || eventMessage CONTAINS[c] "vlc2ss" || eventMessage CONTAINS[c] "VLC2SS"' \
        > "$case_dir/unified.log" 2> "$case_dir/unified.err" || true
}

write_common_state

COMMON_DUMMY_ARGS=(
    -I dummy
    --no-video
    --no-media-library
    --no-auto-preparse
    --no-audio-time-stretch
    --play-and-exit
)

COMMON_GUI_ARGS=(
    --no-video
    --no-media-library
    --no-auto-preparse
    --no-audio-time-stretch
)

VLC2SS_SAFE_ARGS=(
    --aout=vlc2ss
    --vlc2ss-output=null
    --vlc2ss-debug
)

run_case control_ignore_config_adummy_stereo plain \
    --ignore-config "${COMMON_DUMMY_ARGS[@]}" --aout=adummy "$STEREO_FIXTURE"

run_case stable_ignore_config_safe_stereo overlay \
    --ignore-config "${COMMON_DUMMY_ARGS[@]}" "${VLC2SS_SAFE_ARGS[@]}" "$STEREO_FIXTURE"

run_case stable_ignore_config_safe_7_1 overlay \
    --ignore-config "${COMMON_DUMMY_ARGS[@]}" "${VLC2SS_SAFE_ARGS[@]}" "$SEVEN_ONE_FIXTURE"

run_case normal_config_overlay_no_explicit_aout_stereo overlay \
    "${COMMON_DUMMY_ARGS[@]}" "$STEREO_FIXTURE"

if [ "${#MEDIA_FILES[@]}" -gt 0 ]; then
    first_media=${MEDIA_FILES[0]}
    run_case control_ignore_config_adummy_user_media plain \
        --ignore-config "${COMMON_DUMMY_ARGS[@]}" --aout=adummy "$first_media"
    run_case normal_config_plain_user_media plain \
        "${COMMON_DUMMY_ARGS[@]}" "$first_media"
    run_case normal_config_overlay_no_explicit_aout_user_media overlay \
        "${COMMON_DUMMY_ARGS[@]}" "$first_media"
    run_case stable_ignore_config_safe_user_media overlay \
        --ignore-config "${COMMON_DUMMY_ARGS[@]}" "${VLC2SS_SAFE_ARGS[@]}" "$first_media"
    run_case stable_gui_like_safe_user_media overlay \
        --ignore-config "${COMMON_GUI_ARGS[@]}" "${VLC2SS_SAFE_ARGS[@]}" "$first_media"
fi

copy_new_crashes "$OUT_DIR/crashes"
{
    printf 'crash_matrix_status=ok\n'
    printf 'evidence_dir=%s\n' "$OUT_DIR"
    printf 'case_count=%s\n' "$(find "$OUT_DIR/cases" -mindepth 1 -maxdepth 1 -type d | wc -l | tr -d ' ')"
    printf 'crash_report_count=%s\n' "$(find "$OUT_DIR/crashes" -type f \( -name 'VLC*.ips' -o -name 'VLC*.crash' \) | wc -l | tr -d ' ')"
} | tee "$OUT_DIR/summary.txt"
