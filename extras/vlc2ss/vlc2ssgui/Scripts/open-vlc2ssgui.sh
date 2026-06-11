#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_DIR="$("${SCRIPT_DIR}/build-app-bundle.sh")"

open -n -F "${APP_DIR}"
echo "Launched ${APP_DIR}"
