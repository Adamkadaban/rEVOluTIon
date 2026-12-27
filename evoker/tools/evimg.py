"""App images (EVXA): code and constants run in place from the archive.

Layout: 64-byte header, text (code and constants, never copied), initial RAM
image (GOT first, then data), and a table of RAM word offsets to relocate.
Words at or above RAM_LINK move with the RAM block and words at or above
TEXT_LINK move with the archive file. See evoker/sdk/app_loader.c.
"""
import struct

MAGIC = b"EVXA"
VERSION = 1
HEADER = struct.Struct("<4sHH9I20x")
HEADER_SIZE = 64
FIELDS = ("magic version header_size text_size data_size bss_size heap_min "
          "stack_size entry got reloc_count flags").split()
FLAG_DIRECT_SCREEN = 1          # the app draws on the screen, without a back buffer
TEXT_LINK = 0x08000000          # api/app.ld
RAM_LINK = 0x20000000
IMAGE_MAX = 0x200000            # sanity bound; the archive itself is 3 MiB
RAM_MAX = 0x180000
DEFAULT_STACK = 0x4000
MIN_STACK = 0x400

R_ARM_ABS32, R_ARM_TARGET1, R_ARM_GOT_BREL = 2, 38, 26
IGNORED = (0, 40)               # R_ARM_NONE, R_ARM_V4BX
# PC24, REL32, Thumb branches, CALL/JUMP24, PREL31, PC-relative MOVW/T.
PC_REL = {1, 3, 10, 28, 29, 30, 42, 45, 46, 49, 50, 51, 52, 53, 54, 102, 103}
SHF_ALLOC = 2


def require(ok, message):
    if not ok:
        raise ValueError(message)


class Elf:
    def __init__(self, data, kind):
        self.data = data
        require(len(data) >= 52 and data[:7] == b"\x7fELF\x01\x01\x01",
                "expected ELF32 little endian")
        typ, machine, version, self.entry, _, pos, _, eh, _, _, stride, count, names = \
            struct.unpack_from("<HH5I6H", data, 16)
        require((typ, machine, version, eh, stride) == (kind, 40, 1, 52, 40),
                "unexpected ARM ELF type or header")
        require(names < count and pos + count*40 <= len(data), "invalid section table")
        self.sections = list(struct.iter_unpack("<10I", data[pos:pos+count*40]))
        strings = self.contents(names, 3)
        self.names = [self.string(strings, s[0]) for s in self.sections]

    @staticmethod
    def string(table, offset):
        end = table.find(b"\0", offset)
        require(end >= 0, "invalid ELF string")
        return table[offset:end]

    def contents(self, index, kind):
        require(index < len(self.sections), "invalid section index")
        s = self.sections[index]
        end = s[4]+s[5]
        require(s[1] == kind and end <= len(self.data), "invalid ELF section type or bounds")
        return self.data[s[4]:end]

    def symbols(self, index):
        raw = self.contents(index, 2)
        require(self.sections[index][9] == 16 and not len(raw)%16, "invalid symbol table")
        return list(struct.iter_unpack("<IIIBBH", raw))


def object_entry(data):
    obj = Elf(data, 1)
    defined = set()
    for i, s in enumerate(obj.sections):
        if s[1] == 2:
            names = obj.contents(s[6], 3)
            for name, _, _, info, _, section in obj.symbols(i):
                if section and info >> 4:
                    defined.add(obj.string(names, name))
    for entry in ("_start", "app_main"):
        if entry.encode() in defined:
            return entry
    raise ValueError("expected _start or app_main (use extern \"C\" in C++)")


def is_image(data):
    return bytes(data[:4]) == MAGIC


def validate(data):
    """Check one complete image and return its header fields."""
    require(HEADER_SIZE <= len(data) <= IMAGE_MAX, "not an app image (invalid length)")
    h = dict(zip(FIELDS, HEADER.unpack_from(data)))
    require(h["magic"] == MAGIC and h["version"] == VERSION and
            h["header_size"] == HEADER_SIZE, "not an app image (invalid header)")
    sizes = [h[k] for k in ("text_size", "data_size", "bss_size", "heap_min", "stack_size")]
    require(not any(s % 4 for s in sizes), "image sizes must be word multiples")
    require(h["entry"] < h["text_size"] and not h["entry"] % 2, "invalid image entry")
    require(h["got"] % 4 == 0 and h["got"] <= h["data_size"], "invalid image GOT offset")
    require(not h["flags"] & ~FLAG_DIRECT_SCREEN, "image needs a newer SDK")
    require(h["stack_size"] >= MIN_STACK, f"the stack needs at least {MIN_STACK} bytes")
    require(sum(sizes[1:]) < RAM_MAX, "image needs more RAM than the calculator has")
    start = HEADER_SIZE + h["text_size"] + h["data_size"]
    require(start + 4 * h["reloc_count"] == len(data), "image length does not match its header")
    previous = -4
    for i, (off,) in enumerate(struct.iter_unpack("<I", memoryview(data)[start:])):
        require(not off % 4 and previous < off < h["data_size"], "invalid image relocation")
        previous = off
        value, = struct.unpack_from("<I", data, HEADER_SIZE + h["text_size"] + off)
        require(value == 0 or TEXT_LINK <= value <= TEXT_LINK + h["text_size"] or
                RAM_LINK <= value <= RAM_LINK + sum(sizes[1:3]),
                "image relocation points outside the image")
    return h


def from_elf(elf_bytes, heap_min=0, stack_size=DEFAULT_STACK, flags=0):
    """Convert an executable linked with api/app.ld and --emit-relocs."""
    elf = Elf(elf_bytes, 2)

    def section(name, kind=1):
        require(elf.names.count(name) == 1, f"missing or duplicate {name.decode()} section")
        i = elf.names.index(name)
        return i, elf.sections[i], elf.contents(i, kind) if kind == 1 else b""

    text_i, text_s, text = section(b".text")
    _, got_s, got = section(b".got")
    data_i, data_s, data = section(b".data")
    _, bss_s, _ = section(b".bss", 8)
    require(text_s[3] == TEXT_LINK and got_s[3] == RAM_LINK, "app linked at the wrong address")
    require(data_s[3] == RAM_LINK + len(got) and not len(got) % 4, "data must follow the GOT")
    ram = got + data
    require(bss_s[3] == RAM_LINK + len(ram), "BSS must follow data")
    require(elf.entry & 1 and TEXT_LINK <= elf.entry < TEXT_LINK + len(text),
            "entry point must be Thumb code in the text section")

    offsets = {i for i in range(0, len(got), 4) if struct.unpack_from("<I", got, i)[0]}
    for i, s in enumerate(elf.sections):
        if s[1] not in (4, 9) or not elf.sections[s[7]][2] & SHF_ALLOC:
            continue
        require(s[1] == 9 and s[9] == 8, "expected ARM REL entries")
        symbols = elf.symbols(s[6])
        names = elf.contents(elf.sections[s[6]][6], 3)
        for addr, info in struct.iter_unpack("<II", elf.contents(i, 9)):
            kind, sym = info & 255, symbols[info >> 8]
            if kind in IGNORED or kind == R_ARM_GOT_BREL:
                continue
            label = elf.string(names, sym[0]).decode("ascii", "replace") or f"section {sym[5]}"
            if kind in PC_REL:
                # Text and RAM move separately, so only text can be reached this way.
                require(s[7] == text_i and sym[5] in (0, text_i),
                        f"PC-relative reference to {label} at {addr:#x}; "
                        "compile with the flags from build_app.py")
                continue
            require(kind in (R_ARM_ABS32, R_ARM_TARGET1),
                    f"unsupported ARM relocation {kind} against {label} at {addr:#x}")
            if sym[5] == 0xFFF1 or not sym[5]:          # absolute, or undefined weak
                continue
            require(s[7] == data_i, f"address of {label} stored in constant data at {addr:#x}; "
                                    "compile with the flags from build_app.py")
            off = addr - RAM_LINK
            require(not off % 4, f"unaligned pointer to {label} at {addr:#x}")
            offsets.add(off)
    header = HEADER.pack(MAGIC, VERSION, HEADER_SIZE, len(text), len(ram), bss_s[5],
                         heap_min, stack_size, (elf.entry & ~1) - TEXT_LINK, 0, len(offsets), flags)
    image = header + text + ram + struct.pack(f"<{len(offsets)}I", *sorted(offsets))
    validate(image)
    return image
