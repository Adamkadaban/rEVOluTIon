#!/usr/bin/env python3
"""Convert a Game Boy ROM into archive files for the emulator.

usage: mkrom.py GAME.gb OUTPUT_DIR [--title TITLE]

The emulator reads the ROM in place. Archive files are limited to 1 MB, so it is
split, and 16 KB banks with the same contents are stored once. The format is
described in src/app.h (Rom).

No games are included with rEVOluTIon. Use your own copies.
"""
import argparse
from pathlib import Path
import re
import struct
import sys
import zipfile
import zlib

MAGIC = b"EGB1"
PART_MAGIC = b"EGB2"
SAVE = struct.Struct("<4sI8xII8x")  # src/store.c
SAVE_VERSION = 29               # offset in it
BANK = 0x4000
BANKS_PER_FILE = 42             # src/store.c
# Every file needs zeros in bytes 8 to 15, see LISTABLE in src/app.h.
HEADER = struct.Struct("<4sI8xHHB3x8s24s")
LOGO = bytes.fromhex("ceed6666cc0d000b03730083000c000d0008111f8889000e")
CARTRIDGES = {0, 1, 2, 3, 5, 6, 8, 9, *range(0x0F, 0x14), *range(0x19, 0x1F)}
# The menu of the "Pokemon Red-Blue 2-in-1" opens its mapper with this code.
MULTICART = bytes.fromhex("3ec0ea00003ea1ea00a0")
DIGITS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"


class RomError(ValueError):
    pass


def read_rom(path):
    """The ROM in a file, or the only one in a ZIP file."""
    path = Path(path)
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            names = [n for n in archive.namelist() if n.lower().endswith((".gb", ".gbc"))]
            if len(names) != 1:
                raise RomError("the ZIP file needs exactly one .gb or .gbc file")
            return archive.read(names[0])
    return path.read_bytes()


def game_id(data):
    """The start of the file names: GB and four letters or digits."""
    value, text = zlib.crc32(data), ""
    for _ in range(4):
        value, digit = divmod(value, 36)
        text += DIGITS[digit]
    return "GB" + text


def rom_title(data):
    raw = data[0x134:0x143 if data[0x143] & 0x80 else 0x144]
    return raw.split(b"\0")[0].decode("ascii", "replace").strip()


def convert(data, title=None):
    """Return the archive files as a dictionary."""
    if len(data) < 0x8000 or data[0x104:0x104 + len(LOGO)] != LOGO:
        raise RomError("not a Game Boy ROM")
    if data[0x147] not in CARTRIDGES:
        raise RomError(f"cartridge type {data[0x147]:#04x} is not supported")
    if len(data) > 8 << 20:
        raise RomError("the ROM is too large")
    data += b"\xff" * (-len(data) % BANK)
    order = {}
    index = [order.setdefault(bank, len(order)) for bank in
             (data[i:i + BANK] for i in range(0, len(data), BANK))]
    stored = list(order)
    crc, name = zlib.crc32(data), game_id(data)
    multicart = MULTICART in data[:BANK]
    title = (title or (multicart and "POKEMON RED-BLUE") or rom_title(data) or "GAME").encode("ascii", "replace")[:23]
    header = HEADER.pack(MAGIC, crc, len(index), len(stored), multicart,
                         name.encode(), title) + struct.pack(f"<{len(index)}H", *index)
    header += bytes(-len(header) % 4)
    files = {}
    for part in range(0, len(stored), BANKS_PER_FILE):
        start = header if not part else PART_MAGIC + struct.pack("<I8x", crc)
        files[name + chr(ord("A") + part // BANKS_PER_FILE)] = \
            start + b"".join(stored[part:part + BANKS_PER_FILE])
    return files


def read_save(data):
    """The number and the memory of a battery save (src/store.c), or None if damaged."""
    if len(data) <= SAVE.size:
        return None
    magic, number, size, crc = SAVE.unpack_from(data)
    memory, at = bytearray(), SAVE.size
    if magic != b"EGBS" or data[SAVE_VERSION] != 1:
        return None
    while len(memory) < size and at + 1 < len(data):
        count = data[at]
        if count < 128:
            memory += data[at + 1:at + 2 + count]
            at += 2 + count
        else:
            memory += data[at + 1:at + 2] * (count - 125)
            at += 2
    return (number, bytes(memory)) if len(memory) == size and zlib.crc32(memory) == crc else None


def sav_files(rom, memory):
    """Save memory as .sav files by title. `rom` is a game's first file, or empty."""
    title, multicart = "", 0
    if len(rom) >= HEADER.size and rom.startswith(MAGIC):
        *_, multicart, _, title = HEADER.unpack_from(rom)
        title = re.sub(r"[^\w .()+&'-]", "_", title.split(b"\0")[0].decode("ascii", "replace"))
        title = title.strip(" .")
    if not multicart:
        return {title: memory} if any(memory) else {}
    # The 2-in-1 gives each of its games a half. Pokemon draws in the first bank, and
    # saves in the others.
    half = len(memory) // 2
    games = {"Pokemon Blue": memory[:half], "Pokemon Red": memory[half:]}
    return {name: part for name, part in games.items() if any(part[0x2000:])}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("rom", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--title")
    args = parser.parse_args()
    try:
        result = convert(read_rom(args.rom), args.title)
    except (OSError, RomError, zipfile.BadZipFile) as exc:
        sys.exit(f"error: {exc}")
    args.output.mkdir(parents=True, exist_ok=True)
    for name, content in result.items():
        (args.output / name).write_bytes(content)
        print(name, len(content))
