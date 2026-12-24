#!/usr/bin/env python3
"""Pack a compiled EVOKER app binary into one installable .evapp file.

An EV2I image (output of build_app.py or api/build_app.sh) is validated and
packed as EVAP v2. A legacy raw code binary is packed as EVAP v1.

Usage:
    python3 evoker/tools/pack_app.py app.bin app.evapp --title "MY APP" --desc "Short description" [--icon HEX]
"""
import argparse
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import evopack


def main() -> int:
    parser = argparse.ArgumentParser(description="Pack an EVOKER app into one .evapp file")
    parser.add_argument("binary", type=Path, help="compiled app: EV2I image or legacy raw binary")
    parser.add_argument("output", type=Path, help="output .evapp file")
    parser.add_argument("--title", required=True, help="launcher title")
    parser.add_argument("--desc", default="", help="launcher description")
    parser.add_argument("--icon", help="8x8 icon as 16 hex digits")
    args = parser.parse_args()
    try:
        data = evopack.build_app_package(args.binary.read_bytes(), args.title, args.desc, args.icon)
    except (OSError, ValueError) as exc:
        print(f"error: {exc}")
        return 1
    args.output.write_bytes(data)
    version = evopack.parse_app_package(data)["version"]
    print(f"wrote {args.output} (EVAP v{version}, {len(data)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
