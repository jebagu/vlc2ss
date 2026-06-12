#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACKAGE_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${PACKAGE_DIR}/../../.." && pwd)"
CONFIGURATION="${VLC2SSGUI_CONFIGURATION:-debug}"
LOGO_ASSET_DIR="${PACKAGE_DIR}/Assets/VLC2SSLogo"

xml_escape() {
  local value="$1"
  value="${value//&/&amp;}"
  value="${value//</&lt;}"
  value="${value//>/&gt;}"
  value="${value//\"/&quot;}"
  value="${value//\'/&apos;}"
  printf '%s' "${value}"
}

GIT_COMMIT="$(git -C "${REPO_ROOT}" rev-parse --verify HEAD 2>/dev/null || true)"
if [ -n "${GIT_COMMIT}" ] && ! git -C "${REPO_ROOT}" diff --quiet --ignore-submodules HEAD 2>/dev/null; then
  GIT_COMMIT="${GIT_COMMIT}-dirty"
fi
GIT_BRANCH="$(git -C "${REPO_ROOT}" rev-parse --abbrev-ref HEAD 2>/dev/null || true)"
GIT_REF_KIND="branch"
GIT_REF_NAME="${GIT_BRANCH}"
if [ -z "${GIT_REF_NAME}" ] || [ "${GIT_REF_NAME}" = "HEAD" ]; then
  GIT_REF_NAME="$(git -C "${REPO_ROOT}" describe --tags --exact-match HEAD 2>/dev/null || true)"
  GIT_REF_KIND="tag"
fi
GIT_COMMIT_ESCAPED="$(xml_escape "${GIT_COMMIT:-not embedded}")"
GIT_BRANCH_ESCAPED="$(xml_escape "${GIT_BRANCH:-not embedded}")"
GIT_REF_NAME_ESCAPED="$(xml_escape "${GIT_REF_NAME:-not embedded}")"
GIT_REF_KIND_ESCAPED="$(xml_escape "${GIT_REF_KIND:-not embedded}")"

swift build --package-path "${PACKAGE_DIR}" -c "${CONFIGURATION}" >&2
BIN_DIR="$(swift build --package-path "${PACKAGE_DIR}" -c "${CONFIGURATION}" --show-bin-path | tail -n 1)"

APP_DIR="${PACKAGE_DIR}/.build/VLC2SSGUI.app"
EXECUTABLE="${APP_DIR}/Contents/MacOS/VLC2SSGUI"

rm -rf "${APP_DIR}"
mkdir -p "${APP_DIR}/Contents/MacOS" "${APP_DIR}/Contents/Resources"
cp "${BIN_DIR}/VLC2SSGUI" "${EXECUTABLE}"
chmod +x "${EXECUTABLE}"
cp "${LOGO_ASSET_DIR}/VLC2SS.icns" "${APP_DIR}/Contents/Resources/VLC2SS.icns"
cp "${LOGO_ASSET_DIR}/VLC2SSRibbonMark.png" "${APP_DIR}/Contents/Resources/VLC2SSRibbonMark.png"

if [ -d "${REPO_ROOT}/modules/audio_output/vlc2ss/renderers" ]; then
  rsync -a --delete \
    "${REPO_ROOT}/modules/audio_output/vlc2ss/renderers/" \
    "${APP_DIR}/Contents/Resources/renderers/"
fi

cat > "${APP_DIR}/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleDevelopmentRegion</key>
  <string>en</string>
  <key>CFBundleExecutable</key>
  <string>VLC2SSGUI</string>
  <key>CFBundleIconFile</key>
  <string>VLC2SS</string>
  <key>CFBundleIdentifier</key>
  <string>app.vlc2ss.gui</string>
  <key>CFBundleInfoDictionaryVersion</key>
  <string>6.0</string>
  <key>CFBundleName</key>
  <string>VLC2SSGUI</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>CFBundleShortVersionString</key>
  <string>0.1.0</string>
  <key>CFBundleVersion</key>
  <string>1</string>
  <key>VLC2SSGitCommit</key>
  <string>${GIT_COMMIT_ESCAPED}</string>
  <key>VLC2SSGitBranch</key>
  <string>${GIT_BRANCH_ESCAPED}</string>
  <key>VLC2SSGitRefName</key>
  <string>${GIT_REF_NAME_ESCAPED}</string>
  <key>VLC2SSGitRefKind</key>
  <string>${GIT_REF_KIND_ESCAPED}</string>
  <key>LSMinimumSystemVersion</key>
  <string>13.0</string>
  <key>NSPrincipalClass</key>
  <string>NSApplication</string>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
PLIST

echo "${APP_DIR}"
