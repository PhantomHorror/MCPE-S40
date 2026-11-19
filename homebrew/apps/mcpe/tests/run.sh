#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app=$(cd "$(dirname "$0")/.." && pwd)
sdk=$(cd "$app/../.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
python3 "$sdk/tools/gen_imports.py" "$build"
cd "$build"
"${CC:-clang}" -std=c11 -g -O1 -fwrapv -fsanitize=address,undefined -fno-sanitize-recover=all -I"$sdk/include" -I"$app/native" -I"$build" "$app/tests/audio/test_sound.c" "$app/native/snd.c" "$app/native/fx.c" -lm -o test_sound
./test_sound
"${CC:-clang}" -std=c11 -g -O1 -fwrapv -fsanitize=address,undefined -fno-sanitize-recover=all -I"$sdk/include" -I"$app/native" -I"$build" "$app"/tests/*.c "$app"/native/*.c "$sdk/src/native/input/input.c" -lm -o test_host
./test_host
