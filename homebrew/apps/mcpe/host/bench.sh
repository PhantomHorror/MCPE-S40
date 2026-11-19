#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app=$(cd "$(dirname "$0")/.." && pwd)
sdk=$(cd "$app/../.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
bash "$app/tools/assets.sh"
python3 "$sdk/tools/gen_imports.py" "$build"
sources=("$app/host/bench.c" "$app/tests/s40_stub.c" "$app"/native/*.c
         "$sdk/src/native/input/input.c" "${MCPE_ASSETS_BUILD:-$sdk/build/mcpe-assets}/assets_data.c")
flags=(-std=c11 -O2 -fwrapv "-I$app/native" "-I$sdk/include" "-I$build")
if [[ $# -gt 1 ]]; then
    case $2 in
        120|180|240) flags+=("-DMCPE_BENCH_WIDTH=$2") ;;
        *) echo "Scene width must be 120, 180 or 240" >&2; exit 2 ;;
    esac
fi
case ${1:-host} in
    host)
        "${CC:-cc}" "${flags[@]}" -DMCPE_HOST "${sources[@]}" -lm -o "$build/bench"
        "$build/bench" ;;
    arm)
        source "$sdk/../tools/env.sh"
        S40_APP_DIR=$app PROJECT_DIR=$sdk source "$app/build-config.sh"
        armgcc=${ARM_GCC:-arm-none-eabi-gcc}
        flags+=("${APP_FLAGS[@]}")
        sysroot=$("$armgcc" -print-sysroot)
        if [[ -z $sysroot ]]; then
            lib=$("$armgcc" -print-file-name=libc.a)
            sysroot=$(cd "$(dirname "$lib")/.." && pwd)
        fi
        objects=()
        for source in "${sources[@]}"; do
            obj="$build/$(basename "${source%.c}").o"
            "${ARM_CLANG:-$CC}" -target arm-none-eabi -march=armv5te -marm -mfloat-abi=soft \
                --sysroot="$sysroot" -isystem "$sysroot/include" -fPIC -fvisibility=hidden \
                -ffreestanding -fno-builtin -fno-strict-aliasing -ffunction-sections \
                -fdata-sections "${flags[@]}" -DMCPE_BENCH_ARM -c "$source" -o "$obj"
            objects+=("$obj")
        done
        "$armgcc" -mcpu=arm926ej-s -marm --specs=rdimon.specs -Wl,--gc-sections,--no-enum-size-warning,-z,noexecstack \
            "${objects[@]}" -lm -o "$build/bench.elf"
        qemu-system-arm -M versatilepb -cpu arm926 -m 128M -display none -audio none \
            -nic none -serial none -monitor none -semihosting -icount shift=3,sleep=off \
            -device "loader,file=$build/bench.elf,cpu-num=0" ;;
    *) echo "Usage: bash host/bench.sh [host|arm] [120|180|240]" >&2; exit 2 ;;
esac
