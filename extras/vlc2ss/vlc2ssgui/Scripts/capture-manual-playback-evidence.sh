#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACKAGE_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${PACKAGE_DIR}/../../.." && pwd)"

VLC_APP="${VLC2SS_STABLE_VLC_APP:-/Applications/VLC.app}"
VLC_BIN="${VLC_APP}/Contents/MacOS/VLC"
GUI_APP="${VLC2SS_GUI_APP:-${PACKAGE_DIR}/.build/VLC2SSGUI.app}"
PLUGIN_ROOT="${VLC2SS_PLUGIN_ROOT:-${REPO_ROOT}/build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins}"
DATA_ROOT="${VLC2SS_DATA_ROOT:-${REPO_ROOT}/build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share}"
HELPER="${VLC2SS_TELEMETRY_HELPER:-${REPO_ROOT}/build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump}"
MUSIC_ROOT="${VLC2SS_MUSIC_ROOT:-${HOME}/Music}"

usage() {
    cat <<USAGE
Usage:
  $0 init
  $0 preflight OUT_DIR
  $0 music OUT_DIR
  $0 cycle-start OUT_DIR CYCLE
  $0 snapshot OUT_DIR CYCLE LABEL
  $0 cycle-end OUT_DIR CYCLE
  $0 launch-gui OUT_DIR
  $0 launch-vlc-safe OUT_DIR
  $0 launch-vlc-safe-track OUT_DIR TRACK_PATH
  $0 quit-apps OUT_DIR

Environment overrides:
  VLC2SS_STABLE_VLC_APP
  VLC2SS_GUI_APP
  VLC2SS_PLUGIN_ROOT
  VLC2SS_DATA_ROOT
  VLC2SS_TELEMETRY_HELPER
  VLC2SS_MUSIC_ROOT
USAGE
}

require_out() {
    if [ $# -lt 1 ]; then
        usage >&2
        exit 2
    fi
    OUT="$1"
    mkdir -p "$OUT/screenshots" "$OUT/telemetry" "$OUT/logs" "$OUT/cycles"
}

append_note() {
    printf '%s\n' "$*" >> "$OUT/notes.md"
}

process_snapshot() {
    local destination="$1"
    {
        date
        pgrep -fl "VLC|VLC2SSGUI" || true
    } > "$destination"
}

screenshot() {
    local destination="$1"
    screencapture -x "$destination" 2>/dev/null || {
        printf 'screencapture_failed=%s\n' "$destination" >> "$OUT/notes.md"
        return 0
    }
}

telemetry_once() {
    local destination="$1"
    if [ -x "$HELPER" ]; then
        "$HELPER" --json --once > "$destination" 2>"${destination%.json}.stderr" || true
    else
        printf '{"status":"helper_missing","path":"%s"}\n' "$HELPER" > "$destination"
    fi
}

log_tail() {
    local destination="$1"
    local log_file="${HOME}/Library/Logs/VLC2SSGUI/VLC2SSGUI.log"
    if [ -f "$log_file" ]; then
        tail -n 120 "$log_file" > "$destination" || true
    else
        printf 'missing_log=%s\n' "$log_file" > "$destination"
    fi
}

case "${1:-}" in
    init)
        RUN_ID="$(date +%Y%m%d-%H%M%S)"
        OUT="/tmp/vlc2ss-app-playback-${RUN_ID}"
        mkdir -p "$OUT/screenshots" "$OUT/telemetry" "$OUT/logs" "$OUT/cycles"
        {
            printf '# VLC2SSGUI + VLC Manual Playback Evidence\n\n'
            printf 'Run ID: `%s`\n\n' "$RUN_ID"
            printf 'Evidence folder: `%s`\n\n' "$OUT"
            printf '## Paths\n\n'
            printf '%s\n' "- VLC app: \`$VLC_APP\`"
            printf '%s\n' "- VLC binary: \`$VLC_BIN\`"
            printf '%s\n' "- VLC2SSGUI app: \`$GUI_APP\`"
            printf '%s\n' "- Plugin root: \`$PLUGIN_ROOT\`"
            printf '%s\n' "- Data root: \`$DATA_ROOT\`"
            printf '%s\n' "- Telemetry helper: \`$HELPER\`"
            printf '%s\n\n' "- Music root: \`$MUSIC_ROOT\`"
            printf '## Cycle Notes\n\n'
            printf '| Cycle | Track | Heard | Output Device | Volume | Input Meters | Output 1 Meters | Output 2 Meters | Notes |\n'
            printf '| --- | --- | --- | --- | --- | --- | --- | --- | --- |\n'
            for n in 1 2 3 4 5 6 7 8 9 10; do
                printf '| %s |  | human-gated |  |  |  |  |  |  |\n' "$n"
            done
        } > "$OUT/notes.md"
        printf '%s\n' "$OUT"
        ;;

    preflight)
        shift
        require_out "$@"
        {
            printf 'timestamp=%s\n' "$(date)"
            printf 'repo_root=%s\n' "$REPO_ROOT"
            printf 'vlc_app=%s\n' "$VLC_APP"
            printf 'vlc_bin=%s\n' "$VLC_BIN"
            printf 'gui_app=%s\n' "$GUI_APP"
            printf 'plugin_root=%s\n' "$PLUGIN_ROOT"
            printf 'data_root=%s\n' "$DATA_ROOT"
            printf 'helper=%s\n' "$HELPER"
            printf '\n== VLC version ==\n'
            if [ -x "$VLC_BIN" ]; then
                "$VLC_BIN" --version | head -n 1 || true
            else
                printf 'missing executable\n'
            fi
            printf '\n== process list ==\n'
            pgrep -fl "VLC|VLC2SSGUI" || true
            printf '\n== accessibility ==\n'
            osascript -e 'tell application "System Events" to UI elements enabled' 2>&1 || true
            printf '\n== live VLC payload search ==\n'
            if [ -d "${VLC_APP}/Contents/MacOS" ]; then
                find "${VLC_APP}/Contents/MacOS" -iname '*vlc2ss*' -print || true
            else
                printf 'missing app macos dir\n'
            fi
            printf '\n== overlay checks ==\n'
            for path in \
                "$PLUGIN_ROOT/libvlc2ss_plugin.dylib" \
                "$DATA_ROOT" \
                "$DATA_ROOT/lua/extensions/VLC2SS.lua" \
                "$HELPER" \
                "$GUI_APP"; do
                if [ -e "$path" ]; then
                    printf 'ok %s\n' "$path"
                else
                    printf 'missing %s\n' "$path"
                fi
            done
            printf '\n== audio system profile ==\n'
            system_profiler SPAudioDataType 2>/dev/null || true
        } > "$OUT/preflight.txt"
        process_snapshot "$OUT/processes-preflight.txt"
        telemetry_once "$OUT/telemetry/preflight-idle.json"
        log_tail "$OUT/logs/preflight-vlc2ssgui.log"
        ;;

    music)
        shift
        require_out "$@"
        : > "$OUT/music-candidates.tsv"
        find "$MUSIC_ROOT" -type f \( -iname '*.mp3' -o -iname '*.m4a' -o -iname '*.aac' -o -iname '*.aif' -o -iname '*.aiff' -o -iname '*.wav' -o -iname '*.flac' \) -print0 |
            while IFS= read -r -d '' file; do
                summary="$(afinfo "$file" 2>/dev/null | awk '
                    /Data format:/ { data=$0 }
                    /estimated duration:/ { duration=$0 }
                    END {
                        gsub(/^[ \t]+/, "", data)
                        gsub(/^[ \t]+/, "", duration)
                        printf "%s | %s", data, duration
                    }')"
                printf '%s\t%s\n' "$file" "$summary" >> "$OUT/music-candidates.tsv"
            done
        ;;

    cycle-start)
        shift
        require_out "$1"
        cycle="${2:?cycle required}"
        process_snapshot "$OUT/cycles/cycle-${cycle}-process-before.txt"
        telemetry_once "$OUT/telemetry/cycle-${cycle}-start.json"
        screenshot "$OUT/screenshots/cycle-${cycle}-start.png"
        log_tail "$OUT/logs/cycle-${cycle}-start.log"
        ;;

    snapshot)
        shift
        require_out "$1"
        cycle="${2:?cycle required}"
        label="${3:?label required}"
        process_snapshot "$OUT/cycles/cycle-${cycle}-${label}-process.txt"
        telemetry_once "$OUT/telemetry/cycle-${cycle}-${label}.json"
        screenshot "$OUT/screenshots/cycle-${cycle}-${label}.png"
        log_tail "$OUT/logs/cycle-${cycle}-${label}.log"
        ;;

    cycle-end)
        shift
        require_out "$1"
        cycle="${2:?cycle required}"
        process_snapshot "$OUT/cycles/cycle-${cycle}-process-after.txt"
        telemetry_once "$OUT/telemetry/cycle-${cycle}-end.json"
        screenshot "$OUT/screenshots/cycle-${cycle}-end.png"
        log_tail "$OUT/logs/cycle-${cycle}-end.log"
        ;;

    launch-gui)
        shift
        require_out "$@"
        append_note "launch_gui=$(date)"
        open -n "$GUI_APP"
        ;;

    launch-vlc-safe)
        shift
        require_out "$@"
        append_note "launch_vlc_safe=$(date)"
        VLC_PLUGIN_PATH="$PLUGIN_ROOT" \
        VLC_DATA_PATH="$DATA_ROOT" \
        VLC2SS_TELEMETRY_HELPER="$HELPER" \
            "$VLC_BIN" --aout=vlc2ss --vlc2ss-output=null >/tmp/vlc2ss-vlc-safe-launch.log 2>&1 &
        printf '%s\n' "$!" > "$OUT/vlc-safe-launch.pid"
        ;;

    launch-vlc-safe-track)
        shift
        require_out "$1"
        track="${2:?track path required}"
        append_note "launch_vlc_safe_track=$(date)"
        append_note "track=$track"
        VLC_PLUGIN_PATH="$PLUGIN_ROOT" \
        VLC_DATA_PATH="$DATA_ROOT" \
        VLC2SS_TELEMETRY_HELPER="$HELPER" \
            "$VLC_BIN" --aout=vlc2ss --vlc2ss-output=null "$track" >/tmp/vlc2ss-vlc-safe-track-launch.log 2>&1 &
        printf '%s\n' "$!" > "$OUT/vlc-safe-track-launch.pid"
        ;;

    quit-apps)
        shift
        require_out "$@"
        append_note "quit_apps=$(date)"
        osascript -e 'tell application "VLC" to quit' >/dev/null 2>&1 || true
        osascript -e 'tell application "VLC2SSGUI" to quit' >/dev/null 2>&1 || true
        sleep 5
        pkill -x VLC >/dev/null 2>&1 || true
        pkill -x VLC2SSGUI >/dev/null 2>&1 || true
        process_snapshot "$OUT/processes-after-quit-apps.txt"
        ;;

    ""|-h|--help|help)
        usage
        ;;

    *)
        usage >&2
        exit 2
        ;;
esac
