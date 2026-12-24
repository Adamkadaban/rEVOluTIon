#!/usr/bin/env python3
"""Split a production EV2I image into inputs for the QEMU loader harness."""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "evoker" / "tools"))
import evimg  # noqa: E402


def main(path, outdir):
    data = pathlib.Path(path).read_bytes()
    h = evimg.validate_ev2i(data)
    image = data[32:32 + h["image_size"]]
    start = h["fixup_offset"]
    fixups = data[start:start + 4 * h["fixup_count"]]
    out = pathlib.Path(outdir)
    (out / "app.image").write_bytes(image)
    (out / "app.fixups").write_bytes(fixups)
    (out / "app.meta").write_text(
        f"app_entry: .word {h['entry_offset']}\n"
        f"app_bss_size: .word {h['bss_size']}\n"
    )
    print(f"image {len(image)} bytes, bss {h['bss_size']}, "
          f"fixups {h['fixup_count']}, heap {0xF000 - h['bss_size']}")


if __name__ == "__main__":
    main(*sys.argv[1:])
