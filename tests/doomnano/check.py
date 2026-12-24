#!/usr/bin/env python3
"""Compare the DOOM NANO port with Doom Nano CE, frame by frame, on the host.

usage: check.py [REFERENCE_DIR] [--seeds N] [--frames N]

Both games get the same scripted keys and clock. Game state and every pixel
must match. Both use the port's map and artwork, so this checks the logic and
rendering. The port runs under UBSan and ASan.
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

parser = argparse.ArgumentParser()
parser.add_argument("reference", nargs="?", type=Path, default=ROOT / "doom-nano-ce")
parser.add_argument("--seeds", type=int, default=40)
parser.add_argument("--frames", type=int, default=1500)
args = parser.parse_args()

subprocess.run([sys.executable, ROOT / "apps" / "doomnano" / "make_data.py", "--check"], check=True)

common = ["gcc", "-std=gnu11", "-O2", "-fno-builtin", "-ffp-contract=off", "-w",
          "-I", ROOT / "api"]
with tempfile.TemporaryDirectory(dir=HERE) as tmp:
    ref, port = Path(tmp) / "ref", Path(tmp) / "port"
    # The reference links the SDK's float math, which the port includes.
    math = Path(tmp) / "math.o"
    subprocess.run([*common, "-c", ROOT / "api" / "libc" / "math.c", "-o", math], check=True)
    subprocess.run([*common, "-DREFERENCE", "-fsingle-precision-constant",
                    "-I", HERE / "shim", "-I", args.reference / "src",
                    "-I", ROOT / "apps" / "doomnano",
                    HERE / "trace.c", math, "-o", ref], check=True)
    subprocess.run([*common, "-fsanitize=undefined,address", "-fno-sanitize-recover=all",
                    "-I", ROOT / "apps" / "doomnano", HERE / "trace.c", "-o", port], check=True)
    total = deaths = kills = hurt = keys = 0
    for seed in range(args.seeds):
        a, b = (subprocess.run([exe, str(seed), str(args.frames)], check=True,
                               capture_output=True, text=True).stdout.splitlines()
                for exe in (ref, port))
        for x, y in zip(a, b):
            if x != y:
                raise SystemExit(f"seed {seed} differs:\n  ref  {x}\n  port {y}")
        assert len(a) == len(b) == args.frames, (len(a), len(b))
        rows = [line.split() for line in a]
        health = [int(r[4]) for r in rows]
        total += len(a)
        hurt += min(health) < 100
        deaths += min(health) == 0
        kills += any(r[8] != "dead=0" for r in rows)
        keys += any(r[5] != "0" for r in rows)
    print(f"{total} frames identical over {args.seeds} runs "
          f"(damaged in {hurt}, died in {deaths}, killed an imp in {kills}, "
          f"found a key in {keys})")
