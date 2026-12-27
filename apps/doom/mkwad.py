#!/usr/bin/env python3
"""Convert a Doom IWAD into archive files that the Evo port reads in place.

usage: mkwad.py DOOM1.WAD OUTPUT_DIR

The game never copies this data to RAM, so everything is laid out the way the
engine wants to read it from flash (src/w_wad.c, src/p_setup.c):

* Sound and music are dropped; the calculator has no speaker.
* Patches keep the Doom format, but identical columns are stored once and
  shared: column offsets are 16 bits and count back from the patch header.
* TEXTURE1/2 and PNAMES become TEXINFO, with patches resolved to lumps.
* Wall and floor names in maps become numbers, linedefs and sidedefs are split
  into what play needs and what only loading needs, and blockmap lists are
  shared.
* Full-screen pictures and data needed only while loading are ZX7-compressed.
* The HELP pages are dropped: the port shows the calculator's controls instead.

No game data is included with rEVOluTIon. Use your own copy.
"""
import argparse
from pathlib import Path
import re
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "evoker" / "tools"))
import zx7  # noqa: E402

MAGIC = b"EWD1"
FILE_NAMES = ["DOOM" + c for c in "ABCDEFGH"]
FILE_TARGET = 700_000           # start a new archive file beyond this size
FLAG_PAGE = 1                   # lump is a ZX7-compressed 320x200 picture
MAP_LUMPS = ("THINGS LINEDEFS SIDEDEFS VERTEXES SEGS SSECTORS NODES SECTORS "
             "REJECT BLOCKMAP").split()
# F1_START and similar stay: flat numbers set the phase of floor animations.
DROPPED = {"HELP", "HELP1", "HELP2", "GENMIDI", "DMXGUS", "DMXGUSC", "ENDOOM", "PNAMES", "TEXTURE1", "TEXTURE2",
           "P1_START", "P1_END", "P2_START", "P2_END", "P3_START", "P3_END"}
SOUND = re.compile(r"D_|D[SP][A-Z0-9]")


class WadError(ValueError):
    pass


def lump_name(raw):
    return raw.split(b"\0")[0].decode("ascii", "replace").upper()


def read_wad(data):
    if len(data) < 12 or data[:4] not in (b"IWAD", b"PWAD"):
        raise WadError("not a WAD file")
    count, where = struct.unpack_from("<II", data, 4)
    if where + 16 * count > len(data):
        raise WadError("WAD directory is truncated")
    lumps = []
    for i in range(count):
        pos, size, name = struct.unpack_from("<II8s", data, where + 16 * i)
        if size and pos + size > len(data):
            raise WadError(f"lump {lump_name(name)} is truncated")
        lumps.append((lump_name(name), data[pos:pos + size] if size else b""))
    return lumps


def patch_columns(data):
    """Return (width, height, left, top, columns), or None if not a patch."""
    if len(data) < 12:
        return None
    width, height, left, top = struct.unpack_from("<4h", data)
    if not (0 < width <= 1024 and 0 < height <= 512) or len(data) < 8 + 4 * width:
        return None
    columns = []
    for start in struct.unpack_from(f"<{width}I", data, 8):
        p = start
        while True:
            if not 8 + 4 * width <= p < len(data):
                return None
            if data[p] == 0xFF:
                break
            if p + 3 >= len(data):
                return None
            p += data[p + 1] + 4
        columns.append(data[start:p + 1])
    return width, height, left, top, columns


def page_pixels(data):
    """Pixels of an opaque 320x200 picture drawn at the origin, or None."""
    patch = patch_columns(data)
    if not patch or patch[:4] != (320, 200, 0, 0):
        return None
    pixels, drawn = bytearray(64000), bytearray(64000)
    for x, column in enumerate(patch[4]):
        p = 0
        while column[p] != 0xFF:
            top, count = column[p], column[p + 1]
            for k in range(min(count, 200 - top)):
                pixels[(top + k) * 320 + x] = column[p + 3 + k]
                drawn[(top + k) * 320 + x] = 1
            p += count + 4
    return bytes(pixels) if all(drawn) else None


class Output:
    """Archive files under construction. Offsets are relative to each file."""

    def __init__(self):
        self.files = []
        self.pools = []
        self.new_file()

    def new_file(self):
        if len(self.files) == len(FILE_NAMES):
            raise WadError("WAD needs too many archive files")
        self.files.append(bytearray(MAGIC + bytes(4)))
        self.pools.append({})

    def place(self, data):
        if len(self.files[-1]) + len(data) > FILE_TARGET:
            self.new_file()
        out = self.files[-1]
        out.extend(bytes(-len(out) % 4))
        offset = len(out)
        out.extend(data)
        return len(self.files) - 1, offset, len(data)

    def place_patch(self, patch):
        width, height, left, top, columns = patch
        if len(self.files[-1]) + sum(map(len, set(columns))) + 4 * width > FILE_TARGET:
            self.new_file()
        out, pool = self.files[-1], self.pools[-1]
        reach = len(out) + sum(map(len, set(columns))) + 4 - 0xFFFF
        for column in columns:
            if column not in pool or pool[column] < reach:
                pool[column] = len(out)
                out.extend(column)
        out.extend(bytes(-len(out) % 4))
        start = len(out)
        out.extend(struct.pack("<4h", width, height, left, top))
        out.extend(struct.pack(f"<{width}H", *(start - pool[c] for c in columns)))
        return len(self.files) - 1, start, len(out) - start


def select_lumps(lumps):
    """Drop what the engine never reads. Later duplicates win, as in Doom."""
    kept, section = [], None
    for name, data in lumps:
        if name in DROPPED or (section is None and SOUND.match(name)):
            continue
        if name in ("S_START", "P_START", "F_START"):
            section = name[0]
        elif name in ("S_END", "P_END", "F_END"):
            section = None
        kept.append((name, data, section))
    return kept


def build_texinfo(source, index):
    def table(name):
        for lump, data in source:
            if lump == name:
                return data
        return None

    pnames = table("PNAMES")
    if pnames is None or table("TEXTURE1") is None:
        raise WadError("WAD has no wall textures; an IWAD is required")
    patches = [index.get(lump_name(pnames[4 + 8 * i:12 + 8 * i]))
               for i in range(struct.unpack_from("<I", pnames)[0])]
    sizes = {i: struct.unpack_from("<h", data)[0] for i, data in index["#patches"].items()}
    entries, names = [], {}
    for lump in ("TEXTURE1", "TEXTURE2"):
        data = table(lump)
        if data is None:
            continue
        for i in range(struct.unpack_from("<I", data)[0]):
            at, = struct.unpack_from("<I", data, 4 + 4 * i)
            raw = data[at:at + 8]
            width, height, _, count = struct.unpack_from("<hhih", data, at + 12)
            mask = 1
            while mask * 2 <= width:
                mask *= 2
            entry = struct.pack("<8s4H", raw, width, height, mask - 1, count)
            for j in range(count):
                x, y, p = struct.unpack_from("<hhh", data, at + 22 + 10 * j)
                if patches[p] is None:
                    raise WadError(f"texture {lump_name(raw)} uses a missing patch")
                entry += struct.pack("<hhHH", x, y, patches[p], sizes[patches[p]])
            names.setdefault(lump_name(raw), len(entries))
            entries.append(entry)
    offsets, at = [], 4 + 4 * len(entries)
    for entry in entries:
        offsets.append(at)
        at += len(entry)
    return struct.pack(f"<I{len(entries)}I", len(entries), *offsets) + b"".join(entries), names


def packed(data):
    """Compressed lump used only while loading: u32 raw size, ZX7 stream."""
    return struct.pack("<I", len(data)) + zx7.compress(data)


def convert_sidedefs(data, textures, where):
    def texture(raw):
        name = lump_name(raw)
        if name.startswith("-"):
            return 0
        if name not in textures:
            raise WadError(f"{where} uses unknown texture {name}")
        return textures[name]

    count = len(data) // 30
    fixed, rows = bytearray(), []
    for i in range(count):
        x, y, top, bottom, middle, sector = struct.unpack_from("<hh8s8s8sH", data, 30 * i)
        fixed += struct.pack("<hH", y, sector)
        rows.append((x, texture(top), texture(bottom), texture(middle)))
    return struct.pack("<I", count) + bytes(fixed) + columns16(rows)


def columns16(rows):
    """Store rows of 16-bit values by column, low bytes first. Packs better."""
    values = [v & 0xFFFF for column in zip(*rows) for v in column]
    return packed(bytes(v & 255 for v in values) + bytes(v >> 8 for v in values))


def convert_linedefs(data):
    lines = list(struct.iter_unpack("<hhhhhhh", data[:len(data) // 14 * 14]))
    fixed = b"".join(struct.pack("<4h", v1, v2, front, back)
                     for v1, v2, _, _, _, front, back in lines)
    return struct.pack("<I", len(lines)) + fixed + columns16([line[2:5] for line in lines])


def convert_segs(data):
    out = bytearray()
    for v1, v2, angle, line, side, offset in struct.iter_unpack("<HHhHHh", data):
        if line >= 0x8000 or side > 1:
            raise WadError("map is too large")
        out += struct.pack("<HHhHh", v1, v2, angle, line | side << 15, offset)
    return bytes(out)


def convert_sectors(data, flats, where):
    rows = []
    for i in range(len(data) // 26):
        floor, ceiling, fname, cname, light, special, tag = \
            struct.unpack_from("<hh8s8shhh", data, 26 * i)
        numbers = []
        for raw in (fname, cname):
            if lump_name(raw) not in flats:
                raise WadError(f"{where} uses unknown flat {lump_name(raw)}")
            numbers.append(flats[lump_name(raw)])
        rows.append((floor, ceiling, *numbers, light, special, tag))
    return struct.pack("<I", len(rows)) + columns16(rows)


def convert_blockmap(data):
    words = struct.unpack(f"<{len(data) // 2}H", data[:len(data) & ~1])
    blocks = words[2] * words[3]
    out, shared, offsets = list(words[:4]) + [0] * blocks, {}, []
    for at in words[4:4 + blocks]:
        end = at
        while words[end] != 0xFFFF:
            end += 1
        blocklist = words[at:end + 1]
        if blocklist not in shared:
            shared[blocklist] = len(out)
            out.extend(blocklist)
        offsets.append(shared[blocklist])
    out[4:4 + blocks] = offsets
    return struct.pack(f"<{len(out)}H", *out)


def convert(data):
    """Return the archive files as a list of bytes."""
    source = read_wad(data)
    kept = select_lumps(source)
    if not any(re.fullmatch(r"E\dM\d|MAP\d\d", name) for name, _, _ in kept):
        raise WadError("WAD contains no maps")
    index = {name: i for i, (name, _, _) in enumerate(kept)}
    index["#patches"] = {i: d for i, (_, d, s) in enumerate(kept) if s == "P" and d}
    texinfo, textures = build_texinfo(source, index)
    index.pop("#patches")
    first_flat = index.get("F_START", 0) + 1
    flats = {name: i - first_flat for i, (name, d, s) in enumerate(kept) if s == "F" and d}
    kept.append(("TEXINFO", texinfo, None))

    out, places, where, dedupe = Output(), [None] * len(kept), "", {}
    # Sprites and wall patches first, so each group shares one column pool.
    order = sorted(range(len(kept)), key=lambda i: {"S": 0, "P": 1}.get(kept[i][2], 2))
    for i in order:
        name, lump, section = kept[i]
        flags = 0
        if re.fullmatch(r"E\dM\d|MAP\d\d", name):
            where = name
        if not lump:
            place = (0, 0, 0)
        elif (section, lump) in dedupe and name not in MAP_LUMPS:
            place, flags = dedupe[section, lump]
        elif section == "F":
            place = out.place(lump)
        elif section is None and name in MAP_LUMPS:
            if name == "SIDEDEFS":
                lump = convert_sidedefs(lump, textures, where)
            elif name == "SECTORS":
                lump = convert_sectors(lump, flats, where)
            elif name == "LINEDEFS":
                lump = convert_linedefs(lump)
            elif name == "SEGS":
                lump = convert_segs(lump)
            elif name == "BLOCKMAP":
                lump = convert_blockmap(lump)
            elif name == "THINGS":
                lump = packed(lump)
            place = out.place(lump)
        else:
            page = page_pixels(lump) if section is None else None
            patch = patch_columns(lump) if name not in ("TEXINFO", "PLAYPAL", "COLORMAP") and \
                not name.startswith("DEMO") else None
            if page:
                place, flags = out.place(zx7.compress(page)), FLAG_PAGE
            elif patch:
                place = out.place_patch(patch)
            else:
                place = out.place(lump)
            dedupe[section, lump] = place, flags
        places[i] = (*place, flags)

    directory = b"".join(
        struct.pack("<8sII", name.encode("ascii"), flags << 28 | number << 24 | offset, size)
        for (name, _, _), (number, offset, size, flags) in zip(kept, places))
    number, offset, _ = out.place(directory)
    # The last file ends with the table that finds everything else.
    out.files[-1].extend(struct.pack("<4I", number << 24 | offset, len(kept), len(out.files), 0))
    build = zlib.crc32(b"".join(out.files)) or 1
    for f in out.files:
        struct.pack_into("<I", f, 4, build)
    return [bytes(f) for f in out.files]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("wad", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        files = convert(args.wad.read_bytes())
    except (OSError, WadError, struct.error, IndexError) as exc:
        parser.exit(1, f"{args.wad}: {exc}\n")
    args.output.mkdir(parents=True, exist_ok=True)
    for name, data in zip(FILE_NAMES, files):
        (args.output / f"{name}.bin").write_bytes(data)
        print(f"{name}: {len(data)} bytes")
    print(f"total: {sum(map(len, files))} bytes")


if __name__ == "__main__":
    main()
