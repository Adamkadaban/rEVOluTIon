#!/usr/bin/env python3
"""Run a built Doom package on an emulated bare Cortex-M33.

usage: target.py DOOM.WAD [--app FILE] [--frames N] [--ram BYTES]

Plays the title page and the built-in demos. Needs arm-none-eabi-gcc and
qemu-system-arm. See target.c for what is checked.
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT / "evoker" / "tools"), str(ROOT / "apps" / "doom")]
import evopack  # noqa: E402
import mkwad  # noqa: E402

LINK = """
SECTIONS {
  .text 0x10000000 : { KEEP(*(.vectors)) *(.text* .rodata*) . = ALIGN(4); *(.files) }
  .data 0x38300000 : { *(.data*) }
  .bss : { *(.bss* COMMON) }
  stack_top = 0x38310000;
}
"""

parser = argparse.ArgumentParser()
parser.add_argument("wad", type=Path)
parser.add_argument("--app", type=Path, default=ROOT / "apps" / "doom" / "bin" / "doom.evapp")
parser.add_argument("--frames", type=int, default=2000)
parser.add_argument("--ram", type=int, default=460000, help="RAM block, as on the calculator")
args = parser.parse_args()

payload = evopack.validate_app_package(args.app.read_bytes())[evopack.APP_HEADER_SIZE:]
files = mkwad.convert(args.wad.read_bytes())
with tempfile.TemporaryDirectory(dir=HERE) as tmp:
    tmp = Path(tmp)
    (tmp / "link.ld").write_text(LINK)
    (tmp / "app.bin").write_bytes(payload)
    lines = ['.section .files,"a"', ".balign 4", ".global app_file, app_end, files",
             # An odd word, so that nothing relies on more than word alignment.
             ".balign 8", ".word 0", "app_file:", f'.incbin "{tmp}/app.bin"', "app_end:"]
    table = [".balign 4", "files:"]
    for name, data in zip(mkwad.FILE_NAMES, files):
        (tmp / name).write_bytes(data)
        lines += [".balign 4", f"{name}:", f'.incbin "{tmp}/{name}"']
        table += [f'.ascii "{name}"', f".space {8 - len(name)}", f".word {name}, {len(data)}"]
    (tmp / "files.S").write_text("\n".join(lines + table + [".space 16", ""]))
    elf = tmp / "run.elf"
    subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m33+nodsp", "-mthumb", "-mfloat-abi=soft",
                    "-O2", "-ffreestanding", "-fno-tree-loop-distribute-patterns", "-w",
                    "-nostdlib", "-Wl,--no-warn-rwx-segments", f"-DFRAMES={args.frames}u",
                    f"-DARENA_SIZE={args.ram & ~31}u", "-I", ROOT / "api", HERE / "target.c",
                    tmp / "files.S", "-T", tmp / "link.ld", "-lgcc", "-o", elf],
                   env={**os.environ, "TMPDIR": str(tmp)}, check=True)
    run = subprocess.run(["qemu-system-arm", "-M", "mps2-an505", "-nographic", "-monitor", "none",
                          "-serial", "none", "-semihosting-config", "enable=on,target=native",
                          "-icount", "shift=0", "-kernel", elf],
                         capture_output=True, text=True, timeout=1800, stdin=subprocess.DEVNULL)
    print((run.stdout + run.stderr).strip())
sys.exit(run.returncode)
