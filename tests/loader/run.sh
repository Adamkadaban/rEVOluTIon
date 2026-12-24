#!/bin/sh
# Build and run the resident loader tests in QEMU; prints the loader size.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d "$PWD/tests/loader/build.XXXXXX"); trap 'rm -rf "$T"' EXIT
F="-mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft"
${AS_CC:-arm-none-eabi-gcc} $F -c tests/loader/layout.S -o "$T/layout.o"
arm-none-eabi-gcc $F -O1 -g -Wall -ffreestanding -c tests/loader/test_loader.c -o "$T/test_loader.o"
arm-none-eabi-gcc $F -nostartfiles --specs=nosys.specs -T tests/loader/link.ld "$T/test_loader.o" "$T/layout.o" -o "$T/t.elf"
set -- $(arm-none-eabi-nm "$T/layout.o" | awk '$3=="dynamic_base"||$3=="dynamic_end"{print "0x"$1}' | sort)
printf 'dynamic.S: %#x..%#x, %d of 1040 bytes\n' "$1" "$2" $(($2 - $1))
[ $(($2 - $1)) -le 1040 ]
timeout 60 qemu-system-arm -M mps2-an505 -display none -monitor none -serial none \
    -semihosting-config enable=on,target=native -kernel "$T/t.elf"
