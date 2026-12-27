#!/usr/bin/env python3
"""App icons: 16x16 PNG files, or 8x8 one-color icons as 16 hex digits.

Packages hold them as RGB565 with TRANSPARENT for the pixels that are not drawn.
Reads PNG files itself, so that building an app needs no extra Python packages.
"""
import pathlib
import re
import struct
import zlib

SIZE = 16
BYTES = SIZE * SIZE * 2
TRANSPARENT = 0xF81F
HEX_COLOR = (0xED, 0x78, 0x2B)
DEFAULT = pathlib.Path(__file__).resolve().parents[1] / "proto/app.png"


def read_png(data):
    """Return width, height and a list of (r, g, b, a) for a PNG file."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG file")
    pos, body, palette, alpha, header = 8, b"", b"", b"", None
    while pos + 8 <= len(data):
        size, kind = struct.unpack_from(">I4s", data, pos)
        chunk = data[pos + 8:pos + 8 + size]
        pos += size + 12
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", chunk)
        elif kind == b"PLTE":
            palette = chunk
        elif kind == b"tRNS":
            alpha = chunk
        elif kind == b"IDAT":
            body += chunk
    if not header:
        raise ValueError("PNG file has no header")
    width, height, depth, color, _, _, interlaced = header
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(color)
    if interlaced or not channels or depth not in ((1, 2, 4, 8) if color in (0, 3) else (8,)):
        raise ValueError("save the PNG with 8 bits per channel and without interlacing")
    stride, step = (width * channels * depth + 7) // 8, max(1, channels * depth // 8)
    try:
        raw = zlib.decompress(body)
    except zlib.error as exc:
        raise ValueError("PNG file is damaged") from exc
    if len(raw) < (stride + 1) * height:
        raise ValueError("PNG file is damaged")

    pixels, above = [], bytes(stride)
    for y in range(height):
        start = y * (stride + 1)
        mode, row = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = row[i - step] if i >= step else 0
            up, corner = above[i], above[i - step] if i >= step else 0
            if mode == 1:
                row[i] = (row[i] + left) & 255
            elif mode == 2:
                row[i] = (row[i] + up) & 255
            elif mode == 3:
                row[i] = (row[i] + (left + up) // 2) & 255
            elif mode == 4:
                guess = left + up - corner
                row[i] = (row[i] + min((left, up, corner), key=lambda v: abs(guess - v))) & 255
        above = row
        clear = struct.unpack(f">{len(alpha) // 2}H", alpha) if color in (0, 2) else None
        for x in range(width):
            if depth < 8:
                value = row[x * depth // 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1)
            else:
                value = row[x * step]
            if color == 3:
                pixels.append((*palette[value * 3:value * 3 + 3],
                               alpha[value] if value < len(alpha) else 255))
            elif color in (0, 4):
                gray = value * 255 // ((1 << depth) - 1)
                pixels.append((gray, gray, gray, row[x * step + 1] if color == 4 else
                               0 if clear == (value,) else 255))
            else:
                r, g, b = row[x * step:x * step + 3]
                pixels.append((r, g, b, row[x * step + 3] if color == 6 else
                               0 if clear == (r, g, b) else 255))
    return width, height, pixels


def rgb565(r, g, b):
    return r >> 3 << 11 | g >> 2 << 5 | b >> 3


def load(icon=None):
    """Return the packed pixels of a PNG path, 16 hex digits, or the default icon."""
    if isinstance(icon, str) and re.fullmatch(r"[0-9a-fA-F]{16}", icon):
        rows = bytes.fromhex(icon)
        words = [rgb565(*HEX_COLOR) if rows[y // 2] >> (7 - x // 2) & 1 else TRANSPARENT
                 for y in range(SIZE) for x in range(SIZE)]
        return struct.pack(f"<{len(words)}H", *words)
    path = pathlib.Path(icon or DEFAULT)
    try:
        width, height, pixels = read_png(path.read_bytes())
    except OSError as exc:
        raise ValueError(f"icon must be a PNG file or 16 hex digits: {icon}") from exc
    except ValueError as exc:
        raise ValueError(f"{path.name}: {exc}") from exc
    if (width, height) != (SIZE, SIZE):
        raise ValueError(f"{path.name}: icons have {SIZE}x{SIZE} pixels, not {width}x{height}")
    words = []
    for r, g, b, a in pixels:
        word = rgb565(r, g, b)
        words.append(TRANSPARENT if a < 128 else word ^ 1 if word == TRANSPARENT else word)
    return struct.pack(f"<{len(words)}H", *words)
