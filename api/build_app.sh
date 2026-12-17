#!/bin/sh
# Usage: ./build_app.sh input.c output.bin
set -e
IN="$1"; OUT="$2"
TMP="${OUT%.bin}.o"; ELF="${OUT%.bin}.elf"
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ -z "$CC" ]; then
    if command -v arm-linux-gnueabihf-gcc >/dev/null 2>&1; then
        CC=arm-linux-gnueabihf-gcc
    elif command -v arm-none-eabi-gcc >/dev/null 2>&1; then
        CC=arm-none-eabi-gcc
    else
        CC=arm-linux-gnueabihf-gcc
    fi
fi
"$CC" -mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft -Os -fPIC -msingle-pic-base -mpic-register=r9 \
    -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -fno-zero-initialized-in-bss \
    -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-common -I "$DIR" -c "$IN" -o "$TMP"
ld.lld -T "$DIR/app.ld" --entry=app_main -o "$ELF" "$TMP"
llvm-objcopy -O binary "$ELF" "$OUT"
