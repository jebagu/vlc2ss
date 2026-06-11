#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACKAGE_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${PACKAGE_DIR}/../../.." && pwd)"
# Default is the deprecated VLC 4 development harness. Stable install,
# packaging, and distribution must use a VLC 3.0.23-compatible build instead.
BUILD_DIR="${VLC2SS_BUILD_DIR:-${REPO_ROOT}/build-v2}"

echo "== VLC2SSGUI Swift tests =="
swift test --package-path "${PACKAGE_DIR}"

echo "== VLC2SSGUI app bundle =="
"${SCRIPT_DIR}/build-app-bundle.sh"

echo "== VLC2SS first file-backend smoke =="
VLC2SS_BUILD_DIR="${BUILD_DIR}" \
  bash "${REPO_ROOT}/modules/audio_output/vlc2ss/tools/run_first_smoke.sh"

echo "== VLC2SS equal_mono_31 telemetry smoke =="
VLC2SS_BUILD_DIR="${BUILD_DIR}" \
  bash "${REPO_ROOT}/modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh"

echo "== VLC2SS renderer-control auto-stereo smoke =="
VLC2SS_BUILD_DIR="${BUILD_DIR}" \
  bash "${REPO_ROOT}/modules/audio_output/vlc2ss/tools/run_renderer_control_smoke.sh"

echo "== VLC2SS 5.1 renderer smoke =="
VLC2SS_BUILD_DIR="${BUILD_DIR}" \
  bash "${REPO_ROOT}/modules/audio_output/vlc2ss/tools/run_5_1_smoke.sh"

echo "PASS: VLC2SSGUI headless smoke checklist"
