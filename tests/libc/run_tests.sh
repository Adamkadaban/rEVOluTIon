#!/bin/sh
# Tests for api/crt0.S and api/libc. Usage: tests/libc/run_tests.sh
# Output goes to build/libc-test under the workspace root.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
API=$ROOT/api
OUT=$ROOT/build/libc-test
WARN="-Wall -Wextra -Wshadow -Wundef -Wstrict-prototypes -Wmissing-prototypes -Werror"
rm -rf "$OUT"
mkdir -p "$OUT"

# host NAME FLAGS...: build the portable sources for the host, prefix their
# symbols, and run the tests against them.
host() {
    dir=$OUT/host-$1; shift
    mkdir -p "$dir"
    objs=
    for src in string ctype stdlib stdbit malloc printf console compression keypadc graphx math time; do
        gcc -std=gnu11 -O1 -g -ffreestanding -fno-common $WARN -Wno-undef "$@" \
            -I"$API/include" -I"$API" -c "$API/libc/$src.c" -o "$dir/$src.o"
        objs="$objs $dir/$src.o"
    done
    gcc -std=gnu11 -O1 -g -ffreestanding -DEVO_PRINTF_FLOAT=1 "$@" \
        -I"$API/include" -I"$API" -c "$HERE/host_test.c" -o "$dir/test.o"
    nm --defined-only -g $objs "$dir/test.o" |
        awk 'NF == 3 && $3 !~ /^(_*asan|_*ubsan|evo_test_main)/ { print $3, "evot_" $3 }' |
        sort -u > "$dir/syms"
    for o in $objs "$dir/test.o"; do objcopy --redefine-syms="$dir/syms" "$o"; done
    gcc -g "$@" -c "$HERE/host_support.c" -o "$dir/support.o"
    gcc "$@" $objs "$dir/test.o" "$dir/support.o" \
        -Wl,--defsym=main=evo_test_main -o "$dir/test"
    "$dir/test"
}

echo "== host, 64-bit, ASan and UBSan"
host san -fsanitize=address,undefined -fno-sanitize-recover=all
if echo 'int main(void){return 0;}' | gcc -m32 -xc - -o "$OUT/m32" 2>/dev/null; then
    echo "== host, 32-bit"
    host m32 -m32
else
    echo "== host, 32-bit: SKIPPED (no 32-bit host libraries)"
fi

# target NAME CC LD: build runtime and app, then launch it in QEMU.
CFLAGS="-mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft -Os -fno-pic -fno-pie
 -mword-relocations -ffreestanding -ffunction-sections -fdata-sections
 -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-common
 -ffile-prefix-map=$ROOT/="
CLANGFLAGS="--target=armv8m.main-none-eabi -mcpu=cortex-m33+nodsp+nofp -mthumb
 -mfloat-abi=soft -Os -fno-pic -fno-pie -mno-movt -ffreestanding
 -ffunction-sections -fdata-sections -fno-stack-protector
 -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-common
 -ffile-prefix-map=$ROOT/="
GCC=arm-none-eabi-gcc
LIBGCC=$($GCC -mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft -print-libgcc-file-name)

target() {
    name=$1 cc=$2 flags=$3 ld=$4
    dir=$OUT/$name
    mkdir -p "$dir/project"
    echo "== target: $name"
    (
        cd "$dir/project"
        env NAME=test TITLE=Test USE_LIBC=1 CC="$cc" LD="$ld" \
            APP_SOURCES="$HERE/app_main.cpp $HERE/app_c.c" CFLAGS="$flags" \
            python3 "$API/project.py" image
    )
    python3 "$HERE/ev2i_split.py" "$dir/project/bin/test.bin" "$dir"
    $GCC -mcpu=cortex-m33+nodsp -mthumb -I"$dir" -c "$HERE/sim_payload.S" -o "$dir/payload.o"
    $GCC -mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft -O1 -ffreestanding -Wall \
        -c "$HERE/sim_loader.c" -o "$dir/loader.o"
    $GCC -mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft -nostdlib -T "$HERE/sim.ld" \
        "$dir/loader.o" "$dir/payload.o" "$LIBGCC" -o "$dir/sim.elf"
    timeout 60 qemu-system-arm -M mps2-an505 -nographic -monitor none -serial none \
        -semihosting-config enable=on,target=native -kernel "$dir/sim.elf" \
        > "$dir/log" 2>&1 || { cat "$dir/log"; exit 1; }
    diff -u "$HERE/expected.txt" "$dir/log"
    echo "output matches expected.txt"
}

target gcc-bfd "$GCC" "$CFLAGS" arm-none-eabi-ld
target gcc-O3 "$GCC" "$CFLAGS -O3" arm-none-eabi-ld
if command -v clang >/dev/null; then target clang-bfd clang "$CLANGFLAGS" arm-none-eabi-ld; fi
LLD=$(command -v ld.lld || command -v ld.lld-19 || true)
if [ -n "$LLD" ]; then
    target gcc-lld "$GCC" "$CFLAGS" "$LLD"
else
    echo "== target: ld.lld SKIPPED (not installed)"
fi
echo "ALL PASSED"
