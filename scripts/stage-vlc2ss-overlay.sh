#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'USAGE'
Usage: scripts/stage-vlc2ss-overlay.sh --vlc-source PATH [--mode copy|symlink] [--dry-run]

Stages the standalone VLC2SS overlay into an external VLC source tree.

This script is for VLC source/build trees only. It refuses to write into
/Applications/VLC.app.
USAGE
}

mode="copy"
dry_run=0
vlc_source=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --vlc-source)
      [[ $# -ge 2 ]] || { echo "error: --vlc-source requires a path" >&2; exit 2; }
      vlc_source="$2"
      shift 2
      ;;
    --mode)
      [[ $# -ge 2 ]] || { echo "error: --mode requires copy or symlink" >&2; exit 2; }
      mode="$2"
      shift 2
      ;;
    --dry-run)
      dry_run=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "error: unknown argument: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

if [[ -z "$vlc_source" ]]; then
  echo "error: --vlc-source is required" >&2
  usage >&2
  exit 2
fi

case "$mode" in
  copy|symlink) ;;
  *) echo "error: --mode must be copy or symlink" >&2; exit 2 ;;
esac

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
vlc_source="$(cd "$vlc_source" && pwd)"

case "$vlc_source" in
  /Applications/VLC.app|/Applications/VLC.app/*)
    echo "error: refusing to stage into /Applications/VLC.app" >&2
    exit 3
    ;;
esac

entries=(
  "modules/audio_output/vlc2ss.c"
  "modules/audio_output/vlc2ss"
  "share/lua/extensions/VLC2SS.lua"
)

for entry in "${entries[@]}"; do
  src="$repo_root/$entry"
  dst="$vlc_source/$entry"
  if [[ ! -e "$src" ]]; then
    echo "error: missing overlay entry: $entry" >&2
    exit 4
  fi

  if [[ "$dry_run" -eq 1 ]]; then
    echo "stage $mode: $src -> $dst"
    continue
  fi

  mkdir -p "$(dirname "$dst")"
  rm -rf "$dst"
  if [[ "$mode" == "symlink" ]]; then
    ln -s "$src" "$dst"
  else
    if [[ -d "$src" ]]; then
      cp -R "$src" "$dst"
    else
      cp "$src" "$dst"
    fi
  fi
done

echo "VLC2SS overlay staged into $vlc_source"
