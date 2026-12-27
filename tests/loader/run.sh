#!/bin/sh
# Build the app loader and a test app, and run them together in QEMU.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d "$PWD/tests/loader/build.XXXXXX"); trap 'rm -rf "$T"' EXIT
F="-mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft"
python3 - "$T" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, "evoker/tools")
import build_all, build_app, evopack
out = Path(sys.argv[1])
build_all.CC = build_app.find_cc()
build_all.BUILD = out
(out / "launcher.ld").write_text(build_all.LAUNCHER_LD)
size = build_all.build_app_loader(out / "app_loader.bin", (
    "-DHEAP_STATE=0x38180000u", "-DVARIABLES=0x38180100u", "-DARCHIVE_BASE=0x38100000u", "-DARCHIVE_END=0x38180000u"))
image = build_app.build_app("tests/loader/app.c", out / "app.bin")
(out / "app.evapp").write_bytes(evopack.build_app_package(image, "LOADER TEST", ""))
print(f"app loader: {size} of {evopack.APP_LOADER_MAX} bytes")
PY
arm-none-eabi-gcc $F -O1 -g -Wall -ffreestanding -Wa,-I"$T" -nostartfiles --specs=nosys.specs \
    -T tests/loader/link.ld tests/loader/test_loader.c -o "$T/t.elf"
timeout 60 qemu-system-arm -M mps2-an505 -display none -monitor none -serial none \
    -semihosting-config enable=on,target=native -kernel "$T/t.elf"
