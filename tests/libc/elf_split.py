#!/usr/bin/env python3
"""Split a test app ELF into app.image, app.fixups and app.meta.

Applies the relocation policy from SPEC.md and fails on anything the loader
could not fix up. Usage: elf_split.py app.elf outdir
"""
import pathlib
import struct
import sys

ABS32, TARGET1 = 2, 38
# PC-relative or marker relocations: no load-time work needed.
RELATIVE = {0, 3, 10, 30, 40, 42, 51, 102, 103}


def main(path, outdir):
    d = pathlib.Path(path).read_bytes()
    entry, = struct.unpack_from("<I", d, 24)
    shoff, = struct.unpack_from("<I", d, 32)
    shentsize, shnum, shstrndx = struct.unpack_from("<3H", d, 46)
    secs = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]
    names = secs[shstrndx][4]

    def name(s):
        start = names + s[0]
        return d[start:d.index(b"\0", start)].decode()

    by_name = {name(s): (i, s) for i, s in enumerate(secs)}
    index, image = by_name[".image"]
    assert image[3] == 0 and image[5] <= 0x10000
    data = d[image[4]:image[4] + image[5]]
    data += bytes(-len(data) % 4)
    bss = 0
    if ".bss" in by_name:
        sec = by_name[".bss"][1]
        assert sec[1] == 8 and (sec[3] == 0x10000 or sec[5] == 0), "bad .bss"
        bss = sec[5]
    assert bss % 8 == 0 and bss <= 0xF000

    fixups = set()
    for s in secs:
        if s[1] != 9 or s[7] != index:
            continue
        symtab = secs[s[6]]
        for pos in range(s[4], s[4] + s[5], 8):
            off, info = struct.unpack_from("<II", d, pos)
            kind, sym = info & 0xFF, info >> 8
            if kind in RELATIVE:
                continue
            shndx, = struct.unpack_from("<H", d, symtab[4] + sym * 16 + 14)
            if kind not in (ABS32, TARGET1):
                sys.exit(f"unsupported relocation {kind} at {off:#x}")
            if shndx in (0, 0xFFF1):    # undefined weak or absolute
                continue
            assert off % 4 == 0 and off + 4 <= len(data)
            fixups.add(off)

    out = pathlib.Path(outdir)
    (out / "app.image").write_bytes(data)
    (out / "app.fixups").write_bytes(b"".join(struct.pack("<I", f) for f in sorted(fixups)))
    (out / "app.meta").write_text(
        f"app_entry: .word {entry & ~1}\napp_bss_size: .word {bss}\n")
    print(f"image {len(data)} bytes, bss {bss}, fixups {len(fixups)}, "
          f"heap {0xF000 - bss}")


main(*sys.argv[1:])
