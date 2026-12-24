#!/usr/bin/env python3
"""Generate sprite_data.h and level_data.h for DOOM NANO.

All artwork and the level layout are defined in this file. They are original
to the rEVOluTIon project and licensed, like the project, under the GNU GPL v3.
Nothing here is traced or converted from another game.

usage: make_data.py [--check]    --check only verifies the headers are current
"""
from collections import deque
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent

# ---- 1bpp drawing ----------------------------------------------------------


class Bitmap:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [[0] * w for _ in range(h)]

    def set(self, x, y, v=1):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = v

    def rect(self, x0, y0, x1, y1, v=1):
        """Inclusive corners."""
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(x, y, v)

    def poly(self, points, v=1):
        """Fill a polygon, sampling at pixel centres."""
        for y in range(self.h):
            for x in range(self.w):
                inside = False
                for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
                    if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
                        inside = not inside
                if inside:
                    self.set(x, y, v)

    def line(self, x0, y0, x1, y1, v=1, width=1):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            x, y = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
            self.rect(x, y, x + width - 1, y + width - 1, v)

    def disc(self, cx, cy, r, v=1):
        for y in range(self.h):
            for x in range(self.w):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                    self.set(x, y, v)

    def outline_mask(self, solid=()):
        """Everything lit plus a one pixel border; `solid` adds rectangles."""
        m = Bitmap(self.w, self.h)
        for y in range(self.h):
            for x in range(self.w):
                if self.px[y][x]:
                    m.rect(x - 1, y - 1, x + 1, y + 1)
        for box in solid:
            m.rect(*box)
        return m

    def data(self):
        out = []
        for row in self.px:
            row = row + [0] * (-self.w % 8)
            for i in range(0, len(row), 8):
                out.append(int("".join(map(str, row[i:i + 8])), 2))
        return out


# ---- Font: 4x6 cells, top row blank, five rows as hex nibbles ---------------

CHAR_MAP = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.,-_(){}[]#"
GLYPHS = dict(zip(CHAR_MAP, """
    00000
    F999F 26227 F1F8F F171F 99F11 F8F1F F8F9F F1244 F9F9F F9F1F
    69F99 E9E9E F888F E999E F8E8F F8E88 F8B9F 99F99 72227 1119F 9ACA9 8888F
    9FF99 9DFB9 69996 F9F88 699B7 E9EA9 7861E 72222 9999F 99AA4 99FF9 99699
    9971E F168F
    00004 00048 00600 0000F 24442 42224 00000 00000 00000 00000 5F5F5
""".split()))
# "{}" and "[]" are the two halves of 8x6 HUD icons.
HEART = [0x6C, 0xFE, 0xFE, 0x7C, 0x38, 0x10]
KEY_ICON = [0x00, 0x70, 0xDF, 0xDF, 0x75, 0x00]


def font():
    rows = []
    for line in range(6):
        nibbles = []
        for ch in CHAR_MAP:
            if ch in "{}[]":
                byte = (HEART if ch in "{}" else KEY_ICON)[line]
                nibbles.append(byte >> 4 if ch in "{[" else byte & 15)
            else:
                nibbles.append(int(GLYPHS[ch][line - 1], 16) if line else 0)
        rows += [a << 4 | b for a, b in zip(nibbles[::2], nibbles[1::2])]
    return rows


# ---- Title: solid block letters over outlined ones --------------------------


def logo():
    b = Bitmap(72, 47)
    for row, word in enumerate(("DOOM", "NANO")):
        letters = Bitmap(72, 47)
        for i, ch in enumerate(word):
            for gy, nibble in enumerate(GLYPHS[ch]):
                for gx in range(4):
                    if int(nibble, 16) & 8 >> gx:
                        x, y = 1 + i * 18 + gx * 4, 1 + row * 25 + gy * 4
                        letters.rect(x, y, x + 3, y + 3)
            if ch == "M":                       # too coarse at 4x5; add diagonals
                x, y = 1 + i * 18, 1 + row * 25
                letters.rect(x + 4, y, x + 11, y + 19, 0)
                letters.line(x + 1, y, x + 6, y + 9, width=4)
                letters.line(x + 11, y, x + 6, y + 9, width=4)
        for y in range(47):
            for x in range(72):
                if not letters.px[y][x]:
                    continue
                edge = any(not letters.px[y + dy][x + dx]
                           for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
                if edge or row == 0:
                    b.set(x, y)
    b.rect(1, 23, 70, 23)
    return b


# ---- Player weapon: a two-handed coil blaster -------------------------------


def gun():
    b = Bitmap(32, 32)
    b.rect(15, 0, 20, 12)                       # barrel
    b.rect(17, 0, 18, 1, 0)                     # muzzle
    for y in (4, 7, 10):                        # coils
        b.rect(13, y, 22, y + 1)
        b.rect(15, y + 2, 20, y + 2, 0)
    b.poly([(12, 13), (24, 13), (27, 20), (27, 32), (9, 32), (9, 20)])
    b.rect(14, 15, 21, 18, 0)                   # charge window
    for x in (15, 17, 19):
        b.rect(x, 16, x, 17)
    b.rect(10, 20, 26, 20, 0)
    b.poly([(2, 22), (8, 18), (12, 20), (12, 32), (1, 32)])     # gloves
    b.poly([(34, 22), (28, 18), (24, 20), (24, 32), (35, 32)])
    for y in (22, 25, 28):
        b.line(6, y, 12, y, 0)
        b.line(24, y, 30, y, 0)
    b.rect(13, 21, 13, 31, 0)
    b.rect(23, 21, 23, 31, 0)
    return b, b.outline_mask(((13, 12, 23, 20), (12, 20, 24, 31)))


def muzzle_flash():
    b = Bitmap(24, 20)
    b.poly([(12, 0), (14, 6), (20, 3), (17, 9), (24, 12), (17, 13),
            (19, 19), (13, 16), (10, 20), (9, 15), (2, 17), (6, 12),
            (0, 9), (7, 8), (4, 2), (10, 6)])
    b.disc(12, 11, 2, 0)
    return b


# ---- Enemy: a sentry robot. Stand, walk, fire, hit, wrecked -----------------


def robot(frame):
    b = Bitmap(32, 32)
    solid = []
    if frame == 4:
        b.poly([(4, 31), (7, 26), (14, 24), (19, 27), (27, 26), (29, 32), (4, 32)])
        b.rect(8, 28, 14, 29, 0)                # dead visor
        b.line(18, 28, 26, 30, 0)
        b.line(21, 25, 25, 20)                  # bent antenna
        b.set(26, 19)
        b.line(3, 29, 1, 26)
        for x, y in ((11, 21), (12, 18), (10, 15), (16, 22), (17, 19)):     # smoke
            b.rect(x, y, x + 1, y)
        return b, b.outline_mask()

    lean = 2 if frame == 3 else 0
    # antenna and head
    b.line(20 + lean, 4, 22 + lean, 0)
    b.poly([(9 + lean, 4), (22 + lean, 4), (24 + lean, 7), (23 + lean, 12),
            (8 + lean, 12), (7 + lean, 7)])
    if frame == 3:                              # visor knocked out: two crosses
        for x in (11, 18):
            b.line(x + lean, 6, x + 3 + lean, 9, 0)
            b.line(x + 3 + lean, 6, x + lean, 9, 0)
    else:
        b.rect(9, 6, 22, 9, 0)
        if frame == 2:
            b.rect(10, 7, 21, 8)
        else:
            b.rect(12 + 5 * frame, 7, 14 + 5 * frame, 8)        # scanning eye
    # neck and torso
    b.rect(14 + lean, 13, 17 + lean, 13)
    b.poly([(8 + lean, 14), (23 + lean, 14), (20, 23), (11, 23)])
    b.rect(13 + lean, 16, 18 + lean, 16, 0)
    b.rect(13 + lean, 18, 18 + lean, 18, 0)
    solid.append((12, 12, 19, 24))
    # arms, ending in two-pronged clamps
    if frame == 2:
        for side, tip in ((7, 3), (22, 26)):
            b.line(side, 15, tip, 11, width=2)
            b.rect(tip, 6, tip + 1, 11)
        b.rect(1, 5, 2, 8)
        b.rect(29, 5, 30, 8)
        b.disc(15.5, 18, 3)                     # charging core
        b.rect(15, 17, 16, 18, 0)
    elif frame == 3:
        b.line(9, 15, 3, 13, width=2)
        b.line(24, 15, 29, 20, width=2)
        for x, y in ((4, 5), (2, 8), (5, 9), (29, 9), (30, 13)):            # sparks
            b.set(x, y)
    else:
        drop = 2 * frame
        b.line(6, 15, 4, 20 + drop, width=2)
        b.line(24, 15, 26, 22 - drop, width=2)
        for x, y in ((3, 21 + drop), (25, 23 - drop)):
            b.rect(x, y, x + 3, y + 1)
            b.rect(x + 1, y + 1, x + 2, y + 1, 0)
    # legs and feet
    left, right = ((8, 21), (4, 24), (6, 23), (9, 23))[frame]
    b.line(12, 24, left + 2, 29, width=2)
    b.line(18, 24, right, 29, width=2)
    b.rect(left - 1, 30, left + 4, 31)
    b.rect(right - 1, 30, right + 4, 31)
    return b, b.outline_mask(solid)


# ---- Projectile and pickups --------------------------------------------------


def plasma():
    """A four-armed pinwheel."""
    b = Bitmap(16, 16)
    for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        for i in range(3, 8):
            x, y = (i, (i - 3) // 2) if sx * sy > 0 else ((i - 3) // 2, i)
            for t in (0, 1):
                px, py = (x, y + t) if sx * sy > 0 else (x + t, y)
                b.set(int(7.5 + sx * (px + .5)), int(7.5 + sy * (py + .5)))
    b.disc(7.5, 7.5, 4)
    b.disc(7.5, 7.5, 1.6, 0)
    return b, b.outline_mask(((6, 6, 9, 9),))


def medikit():
    """A capsule-topped flask with a heart on the label."""
    b = Bitmap(16, 16)
    b.rect(5, 1, 10, 2)
    b.rect(6, 4, 9, 4)
    b.rect(2, 5, 13, 14)
    for x, y in ((2, 5), (13, 5), (2, 14), (13, 14)):
        b.set(x, y, 0)
    for y, bits in enumerate(("0110110", "1111111", "1111111", "0111110",
                              "0011100", "0001000")):
        for x, bit in enumerate(bits):
            if bit == "1":
                b.set(4 + x, 7 + y, 0)
    return b, b.outline_mask(((4, 6, 11, 13), (5, 3, 10, 3)))


def key():
    """An access key: hexagonal bow, stem and three teeth."""
    b = Bitmap(16, 16)
    b.poly([(3, 3), (7, 3), (9, 7), (7, 12), (3, 12), (0, 7)])
    b.rect(3, 6, 5, 8, 0)
    b.rect(8, 6, 14, 8)
    for x in (10, 12, 14):
        b.rect(x, 9, x, 11 - (x == 12))
    return b, b.outline_mask(((3, 6, 5, 8),))


# ---- Level -------------------------------------------------------------------

WIDTH, HEIGHT = 64, 57
CELLS = {"#": 0xF, ".": 0x0, "P": 0x1, "E": 0x2, "M": 0x8, "K": 0x9}

# Rooms and passages, as inclusive x0, y0, x1, y1 with y counted from the top.
# The plan is a hub with four outer wings joined in a loop, so there are always
# two ways out of a fight.
OPEN = [
    (2, 26, 8, 30), (9, 27, 23, 29),                    # airlock, west passage
    (13, 25, 14, 26), (18, 30, 19, 31),                 # alcoves in it
    (24, 20, 39, 36),                                   # reactor hub
    (31, 13, 32, 19), (24, 3, 39, 12),                  # to the armoury
    (18, 7, 23, 8), (4, 3, 17, 12), (5, 13, 6, 25),     # crew quarters, back down
    (40, 5, 45, 6), (46, 3, 61, 16), (54, 17, 55, 21),  # archive
    (40, 27, 47, 29), (48, 22, 61, 34),                 # loading bay
    (54, 35, 55, 40), (47, 41, 61, 54),                 # caves
    (31, 37, 32, 42), (22, 43, 39, 53), (40, 47, 46, 48),       # south hall
    (16, 48, 21, 49), (3, 42, 15, 54), (5, 31, 6, 41),          # vault, back up
]
WALLS = [
    (28, 24, 35, 32),                                   # reactor casing
    (10, 3, 10, 6), (10, 9, 10, 12), (4, 7, 7, 7), (13, 7, 15, 7),      # bunks
    (49, 5, 51, 5), (54, 5, 59, 5), (48, 8, 53, 8), (56, 8, 59, 8),     # shelves
    (49, 11, 51, 11), (54, 11, 59, 11), (48, 14, 52, 14), (57, 14, 59, 14),
    (51, 25, 52, 26), (57, 24, 58, 25), (51, 30, 51, 32), (56, 29, 58, 30),  # crates
    (47, 41, 49, 43), (59, 41, 61, 42), (52, 44, 53, 46), (57, 45, 58, 45),  # rock
    (47, 53, 48, 54), (55, 49, 57, 51), (60, 48, 61, 50), (50, 50, 50, 51),
    (6, 45, 15, 45), (6, 46, 6, 51), (7, 51, 12, 51), (12, 48, 12, 50),      # vault
]
WALLS += [(x, y, x, y) for x in (27, 31, 32, 36) for y in (5, 10)]           # armoury
WALLS += [(x, y, x, y) for x in range(25, 38, 4) for y in (45, 51)]          # south hall
REOPEN = [(30, 26, 33, 30), (34, 28, 35, 28)]           # inside the casing

ITEMS = {
    "P": [(3, 28)],
    "E": [(18, 28), (26, 22), (37, 34), (32, 28),               # passage, hub
          (26, 7), (37, 8), (30, 4),                            # armoury
          (8, 4), (14, 10), (5, 18),                            # quarters
          (52, 7), (60, 9), (50, 15),                           # archive
          (50, 23), (60, 28), (53, 33),                         # bay
          (51, 48), (60, 46), (53, 53),                         # caves
          (24, 48), (34, 47), (30, 52),                         # south hall
          (9, 43), (10, 53)],                                   # vault
    "M": [(13, 25), (30, 30), (39, 3), (4, 12), (61, 3), (49, 34), (61, 54),
          (22, 43), (3, 54), (19, 31)],
    "K": [(30, 26), (17, 3), (61, 16), (47, 50), (8, 49)],
}


def level():
    grid = [["#"] * WIDTH for _ in range(HEIGHT)]
    for boxes, ch in ((OPEN, "."), (WALLS, "#"), (REOPEN, ".")):
        for x0, y0, x1, y1 in boxes:
            for y in range(y0, y1 + 1):
                for x in range(x0, x1 + 1):
                    grid[y][x] = ch
    for ch, places in ITEMS.items():
        for x, y in places:
            assert grid[y][x] == ".", f"{ch} at {x},{y} is on {grid[y][x]}"
            grid[y][x] = ch
    check_level(grid)
    return ["".join(row) for row in grid]


def check_level(grid):
    border = grid[0] + grid[-1] + [r[0] for r in grid] + [r[-1] for r in grid]
    assert set(border) == {"#"}, "the level must be closed"

    start = ITEMS["P"][0]
    seen, queue = {start}, deque([start])
    while queue:
        x, y = queue.popleft()
        for cell in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if cell not in seen and grid[cell[1]][cell[0]] != "#":
                seen.add(cell)
                queue.append(cell)
    open_cells = {(x, y) for y in range(HEIGHT) for x in range(WIDTH) if grid[y][x] != "#"}
    assert seen == open_cells, f"unreachable: {sorted(open_cells - seen)[:8]}"

    # The game tracks 10 entities, including fireballs, and forgets those more
    # than 10 cells away. Leave room for at least two fireballs everywhere.
    spawns = [p for ch in "EMK" for p in ITEMS[ch]]
    worst = max(sum((x - a) ** 2 + (y - b) ** 2 <= 100 for a, b in spawns)
                for x, y in open_cells)
    assert worst <= 8, f"{worst} entities in range at once"


# ---- Output ------------------------------------------------------------------

NOTICE = """/* %s for DOOM NANO. Generated by make_data.py; do not edit.
 * Original to the rEVOluTIon project. Licensed under the GNU GPL v3.
 */
"""


def array(name, values, size=None):
    lines = [f"static const uint8_t {name}[{size or len(values)}] = {{"]
    for i in range(0, len(values), 16):
        lines.append("    " + ", ".join(f"0x{v:02x}" for v in values[i:i + 16]) + ",")
    return "\n".join(lines + ["};", ""])


def outputs():
    parts = [NOTICE % "Font and sprite bitmaps",
             "/* 1bpp, most significant bit leftmost. A set mask bit is an opaque pixel. */\n",
             array("bmp_font", font()), array("bmp_logo_bits", logo().data()),
             array("bmp_fire_bits", muzzle_flash().data())]
    for name, frames in (("gun", [gun()]), ("imp", [robot(i) for i in range(5)]),
                         ("fireball", [plasma()]), ("items", [medikit(), key()])):
        parts.append(array(f"bmp_{name}_bits", sum((f[0].data() for f in frames), [])))
        parts.append(array(f"bmp_{name}_mask", sum((f[1].data() for f in frames), [])))

    rows = level()
    cells = [CELLS[ch] for row in rows for ch in row]
    packed = [a << 4 | b for a, b in zip(cells[::2], cells[1::2])]
    legend = "\n".join(" *   " + row for row in rows)
    level_text = (NOTICE % "Level map" + "\n/* Two cells per byte, top row first.\n"
                  " * # wall, . floor, P player, E enemy, M medikit, K key\n *\n"
                  + legend + "\n */\n" + array("level_data", packed, "LEVEL_SIZE"))
    return {"sprite_data.h": "\n".join(parts), "level_data.h": level_text}


if __name__ == "__main__":
    for name, text in outputs().items():
        if "--check" not in sys.argv[1:]:
            (HERE / name).write_text(text)
        elif (HERE / name).read_text() != text:
            sys.exit(f"{name} is out of date; run make_data.py")
