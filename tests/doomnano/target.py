#!/usr/bin/env python3
"""Run a built DOOM NANO image on an emulated bare Cortex-M33.

usage: target.py [APP] [--seeds N] [--frames N] [--mhz N]

Seed 0 holds UP from the spawn point; other seeds play random input. Needs
arm-none-eabi-gcc and qemu-system-arm. See target.c for what is checked.
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "evoker" / "tools"))
import evopack  # noqa: E402

LINK = """
SECTIONS {
  .text 0x10000000 : { KEEP(*(.vectors)) *(.text* .rodata*) . = ALIGN(8); *(.app) }
  .data 0x38200000 : { *(.data*) }
  .bss : { *(.bss* COMMON) }
  stack_top = 0x38300000;
}
"""

parser = argparse.ArgumentParser()
parser.add_argument("image", nargs="?", type=Path, default=ROOT / "jailbreak" / "apps" / "doomnano.evapp")
parser.add_argument("--seeds", type=int, default=6)
parser.add_argument("--frames", type=int, default=600)
parser.add_argument("--mhz", type=int, default=100)
args = parser.parse_args()

image = evopack.validate_app_package(args.image.read_bytes())[evopack.APP_HEADER_SIZE:]
with tempfile.TemporaryDirectory(dir=HERE) as tmp:
    tmp = Path(tmp)
    (tmp / "link.ld").write_text(LINK)
    (tmp / "app.bin").write_bytes(image)
    (tmp / "app.S").write_text(f'.section .app,"a"\n.balign 8\n.global app_file\n'
                               f'app_file: .incbin "{tmp / 'app.bin'}"\n')
    failed = False
    for seed in range(args.seeds):
        elf = tmp / "run.elf"
        subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m33+nodsp", "-mthumb", "-mfloat-abi=soft",
                        "-O2", "-ffreestanding", "-fno-tree-loop-distribute-patterns", "-w",
                        "-nostdlib", "-Wl,--no-warn-rwx-segments", f"-DSEED={seed}u", f"-DFRAMES={args.frames}u",
                        f"-DCPU_MHZ={args.mhz}u", "-I", ROOT / "api", HERE / "target.c",
                        tmp / "app.S", "-T", tmp / "link.ld", "-lgcc", "-o", elf],
                       env={**os.environ, "TMPDIR": str(tmp)}, check=True)
        run = subprocess.run(["qemu-system-arm", "-M", "mps2-an505", "-nographic", "-monitor", "none",
                              "-serial", "none", "-semihosting-config", "enable=on,target=native",
                              "-icount", "shift=0", "-kernel", elf],
                             capture_output=True, text=True, timeout=300, stdin=subprocess.DEVNULL)
        print(f"seed {seed}: {(run.stdout + run.stderr).strip()}", flush=True)
        failed |= run.returncode != 0
sys.exit(failed)
