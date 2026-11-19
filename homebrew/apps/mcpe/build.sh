#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app=$(cd "$(dirname "$0")" && pwd)
sdk=$(cd "$app/../.." && pwd)
export S40_APP_DIR="$app"
export S40_BUILD_DIR="${S40_BUILD_DIR:-$sdk/build/mcpe}"
bash "$app/tools/assets.sh"
exec bash "$sdk/build.sh" mcpe
