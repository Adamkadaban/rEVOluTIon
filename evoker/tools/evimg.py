"""Little-endian calculator app images and ARM ELF conversion."""
import struct

APP_IMAGE_MAX = BSS_OFFSET = 0x10000
APP_BSS_MAX = 0xF000
APP_SCRATCH_SIZE = 0x1F000
EV2I_MAGIC = b"EV2I"
EV2I_VERSION = 2
EV2I_HEADER_SIZE = 32
EV2I_MAX_SIZE = 0x20020
APP_PACKAGE_MAX = 0x20080
HEADER = struct.Struct("<4sHH6I")
FIELDS = "magic version header_size image_size entry_offset bss_size fixup_count fixup_offset flags".split()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def parse_ev2i_header(data):
    require(len(data) >= HEADER.size, "truncated EV2I header")
    return dict(zip(FIELDS, HEADER.unpack_from(data)))


def validate_ev2i(data, avail=None):
    n = len(data) if avail is None else avail
    require(32 <= n <= min(len(data), EV2I_MAX_SIZE), "invalid EV2I length")
    h = parse_ev2i_header(data)
    require(h["magic"] == EV2I_MAGIC and h["version"] == 2 and
            h["header_size"] == 32 and not h["flags"], "invalid EV2I header")
    size, entry, bss = h["image_size"], h["entry_offset"], h["bss_size"]
    require(0 < size <= APP_IMAGE_MAX and not size % 4, "invalid image size")
    require(entry < size and not entry % 2, "invalid entry offset")
    require(bss <= APP_BSS_MAX and not bss % 8, "invalid BSS size")
    start = h["fixup_offset"]
    require(start == 32 + size and start + 4*h["fixup_count"] == n,
            "invalid fixup table length or offset")
    previous = -1
    for (off,) in struct.iter_unpack("<I", memoryview(data)[start:n]):
        require(previous < off <= size-4 and not off % 4, "invalid fixup offset or order")
        previous = off
    return h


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


# NONE, PC24, REL32, Thumb branches, CALL/JUMP24, PREL31, PC-relative MOVW/T.
PC_REL = {0, 1, 3, 10, 28, 29, 30, 40, 42, 45, 46, 49, 50, 51, 52, 53, 54, 102, 103}  # 40=V4BX marker, no fixup


def parse_elf_image(elf_bytes):
    elf = Elf(elf_bytes, 2)
    require(elf.names.count(b".image") == 1 and elf.names.count(b".bss") <= 1,
            "missing or duplicate image/BSS")
    idx = elf.names.index(b".image")
    image = elf.contents(idx, 1)
    require(elf.sections[idx][3] == 0 and 0 < len(image) <= APP_IMAGE_MAX,
            "invalid .image address or size")
    bss = 0
    if b".bss" in elf.names:
        s = elf.sections[elf.names.index(b".bss")]
        require(s[1] == 8 and s[3] == BSS_OFFSET, "invalid .bss type/address")
        bss = s[5]
    require(elf.entry & 1, "entry point must be Thumb (bit 0 set)")
    offsets = []
    for i, s in enumerate(elf.sections):
        if s[2] & 2 and s[5] and elf.names[i] not in (b".image", b".bss"):
            raise ValueError(f"unexpected allocated section {elf.names[i]!r}")
        if s[1] not in (4, 9) or s[7] != idx:
            continue
        require(s[1] == 9 and s[9] == 8 and not s[5]%8, "expected ARM REL entries")
        symbols = elf.symbols(s[6])
        for off, info in struct.iter_unpack("<II", elf.contents(i, 9)):
            kind, sym = info & 255, info >> 8
            if kind in (0, 40):              # NONE / V4BX marker
                continue
            require(sym < len(symbols), "invalid relocation symbol")
            _, _, _, binding, _, section = symbols[sym]
            if kind in PC_REL:
                # A PC-relative reference to a moved internal target is
                # unchanged when the image shifts. Absolute or undefined
                # targets would need a different fixup and are rejected.
                require(0 < section < len(elf.sections) and
                        elf.sections[section][2] & 2,
                        f"unsupported PC-relative relocation {kind} to "
                        f"absolute/undefined symbol at {off:#x}")
                continue
            require(kind in (2, 38), f"unsupported ARM relocation {kind} at {off:#x}; use word relocations")
            if section == 0xfff1 or (not section and binding >> 4 == 2):
                continue
            require(0 < section < len(elf.sections), "undefined or invalid relocation symbol")
            offsets.append(off)
    header = HEADER.pack(EV2I_MAGIC, 2, 32, len(image), elf.entry & ~1,
                         bss, len(offsets), 32+len(image), 0)
    result = header + image + struct.pack(f"<{len(offsets)}I", *sorted(offsets))
    validate_ev2i(result)
    return result


build_ev2i_from_elf = parse_elf_image
