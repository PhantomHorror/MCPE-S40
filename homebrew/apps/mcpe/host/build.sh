#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app=$(cd "$(dirname "$0")/.." && pwd)
sdk=$(cd "$app/../.." && pwd)
build="$sdk/build/mcpe-host"
mkdir -p "$build"
bash "$app/tools/assets.sh"
python3 "$sdk/tools/gen_imports.py" "$build"
cc=${CC:-cc}
flags=(-std=c11 -O2 -fwrapv -DMCPE_HOST "-I$app/native" "-I$sdk/include" "-I$build")
read -r -a sdl_cflags <<< "$(pkg-config --cflags sdl2)"
read -r -a sdl_libs <<< "$(pkg-config --libs sdl2)"
"$cc" "${flags[@]}" "${sdl_cflags[@]}" "$app/host/desktop.c" "$app"/native/*.c "$sdk/src/native/input/input.c" "${MCPE_ASSETS_BUILD:-$sdk/build/mcpe-assets}/assets_data.c" "${sdl_libs[@]}" -lm -o "$build/mcpe"
printf 'Built %s\n' "$build/mcpe"
