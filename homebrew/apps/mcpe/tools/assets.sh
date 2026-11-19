#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app=$(cd "$(dirname "$0")/.." && pwd)
sdk=$(cd "$app/../.." && pwd)
dest=${MCPE_ASSETS_BUILD:-$sdk/build/mcpe-assets}
res=${MCPE_RES:-$app/res}
mkdir -p "$dest"
if [[ ! -d "$res" ]]; then
    printf 'Set MCPE_RES to the MinecraftJ2ME res directory.\n' >&2
    exit 1
fi
asset_tmp=$(mktemp "$dest/assets.XXXXXX")
trap 'rm -f "$asset_tmp"' EXIT
python3 "$app/tools/gen_assets.py" "$res" "$asset_tmp"
mv "$asset_tmp" "$dest/assets_data.c"
