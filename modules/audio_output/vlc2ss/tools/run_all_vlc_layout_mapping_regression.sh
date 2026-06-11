#!/usr/bin/env bash
set -euo pipefail

if [[ "${RUN_VLC_LAYOUTS:-0}" != "1" ]]; then
    echo "SKIP: set RUN_VLC_LAYOUTS=1 to run deterministic VLC layout mapping regression"
    exit 0
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../../../.." && pwd)"
BUILD_DIR="${VLC2SS_BUILD_DIR:-${REPO_ROOT}/build-tests-v2}"
REGRESSION_DIR="${BUILD_DIR}/vlc2ss-vlc-layout-regression"
MANIFEST="${REGRESSION_DIR}/manifest.json"
FIXTURE_DIR="${REGRESSION_DIR}/fixtures"
OUTPUT_DIR="${REGRESSION_DIR}/outputs"
LOG_DIR="${REGRESSION_DIR}/logs"
RENDERER_ROOT="${REPO_ROOT}/modules/audio_output/vlc2ss/renderers"

if [[ ! -d "${BUILD_DIR}" ]]; then
    echo "FAIL: headless_playback_failure build directory not found: ${BUILD_DIR}" >&2
    exit 1
fi

trap 'echo "FAIL: channel_map_mismatch deterministic VLC layout mapping regression failed" >&2' ERR

meson test -C "${BUILD_DIR}" test_modules_audio_output_vlc2ss --print-errorlogs

meson compile -C "${BUILD_DIR}" \
    vlc2ss_plugin dummy_plugin filesystem_plugin wav_plugin araw_plugin \
    bin/vlc-static vlc2ss-headless-play \
    >/dev/null

rm -rf "${REGRESSION_DIR}"
mkdir -p "${OUTPUT_DIR}" "${LOG_DIR}"
python3 "${SCRIPT_DIR}/make_vlc_layout_fixtures.py" write "${REGRESSION_DIR}" >/dev/null

while IFS='|' read -r renderer_id layout_name fixture_name raw_name; do
    fixture="${FIXTURE_DIR}/${fixture_name}"
    raw="${OUTPUT_DIR}/${raw_name}"
    log="${LOG_DIR}/${renderer_id}.log"
    if ! (
        cd "${REPO_ROOT}"
        VLC_PLUGIN_PATH="${BUILD_DIR}/modules" \
        VLC2SS_RENDERER_ROOT="${RENDERER_ROOT}" \
        VLC2SS_RENDERER=auto \
        "${BUILD_DIR}/bin/vlc2ss-headless-play" "${fixture}" "${raw}" file \
            >"${log}" 2>&1
    ); then
        echo "FAIL: headless_playback_failure ${renderer_id}" >&2
        echo "Log: ${log}" >&2
        exit 1
    fi
    if ! grep -F "renderer=${renderer_id} " "${log}" >/dev/null; then
        echo "FAIL: wrong_renderer ${renderer_id}" >&2
        echo "Log: ${log}" >&2
        exit 1
    fi
    if ! grep -F "vlc_layout=${layout_name}" "${log}" >/dev/null; then
        echo "FAIL: channel_map_mismatch ${renderer_id} expected layout ${layout_name}" >&2
        echo "Log: ${log}" >&2
        exit 1
    fi
done < <(python3 "${SCRIPT_DIR}/make_vlc_layout_fixtures.py" list "${MANIFEST}")

python3 "${SCRIPT_DIR}/make_vlc_layout_fixtures.py" verify \
    "${MANIFEST}" "${OUTPUT_DIR}"

trap - ERR
echo "PASS: deterministic VLC layout mapping regression"
