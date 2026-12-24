"""ZX7 bitstream encoder/decoder matching Einar Saukas' standard ZX7 format."""
from collections import defaultdict


def compress(data: bytes) -> bytes:
    data = bytes(data)
    if not data:
        return bytes(16)  # end marker only is not valid; callers avoid empty
    out = bytearray()
    bit_pos = 0
    flag_index = -1

    def put_bit(v):
        nonlocal bit_pos, flag_index
        if bit_pos % 8 == 0:
            out.append(0)
            flag_index = len(out) - 1
        if v:
            out[flag_index] |= 0x80 >> (bit_pos % 8)
        bit_pos += 1

    def put_byte(v):
        out.append(v & 0xFF)

    def put_gamma(value):
        # value >= 1: zeros = floor(log2(value)), then binary value
        n = value
        zeros = n.bit_length() - 1
        for _ in range(zeros):
            put_bit(0)
        for i in range(zeros, -1, -1):
            put_bit((n >> i) & 1)

    put_byte(data[0])  # first literal is always raw

    n = len(data)
    # Last occurrence lists for 3-byte prefixes, pruned by max offset.
    index = defaultdict(list)

    def add(pos):
        if pos + 2 < n:
            key = data[pos:pos + 3]
            lst = index[key]
            lst.append(pos)
            if len(lst) > 64:
                del lst[:len(lst) - 64]

    add(0)
    pos = 1
    while pos < n:
        best_len = 0
        best_off = 0
        if pos + 1 < n:
            for cand in reversed(index.get(data[pos:pos + 3], ())):
                off = pos - cand
                if off > 2176:
                    break
                if data[cand:cand + 2] != data[pos:pos + 2]:
                    continue
                max_len = min(65536, n - pos)
                if max_len < 2:
                    break
                length = 2
                while length < max_len and data[cand + length] == data[pos + length]:
                    length += 1
                if length > best_len:
                    best_len, best_off = length, off
                    if length == max_len:
                        break
        if best_len >= 2:
            put_bit(1)
            put_gamma(best_len - 1)
            q = best_off - 1
            if q < 128:
                put_byte(q)
            else:
                q -= 128
                put_byte((q & 127) | 128)
                for i in (3, 2, 1, 0):
                    put_bit((q >> (7 + i)) & 1)
            for p in range(pos, min(pos + best_len, n)):
                add(p)
            pos += best_len
        else:
            put_bit(0)
            put_byte(data[pos])
            add(pos)
            pos += 1

    # End marker: match flag followed by 16 zero bits.
    put_bit(1)
    for _ in range(16):
        put_bit(0)
    return bytes(out)


def decompress(src: bytes, expected_size=None) -> bytes:
    src = bytes(src)
    if not src:
        raise ValueError("empty ZX7 stream")
    pos = 0
    bits = 0
    mask = 0

    def get_byte():
        nonlocal pos
        if pos >= len(src):
            raise ValueError("truncated data")
        v = src[pos]
        pos += 1
        return v

    def get_bit():
        nonlocal bits, mask
        if not mask:
            bits = get_byte()
            mask = 0x80
        v = 1 if bits & mask else 0
        mask >>= 1
        return v

    out = bytearray([get_byte()])
    while True:
        if get_bit() == 0:
            out.append(get_byte())
        else:
            zeros = 0
            while get_bit() == 0:
                zeros += 1
                if zeros > 15:
                    return bytes(out)
            value = 1
            for _ in range(zeros):
                value = (value << 1) | get_bit()
            length = value + 1
            lo = get_byte()
            if lo < 128:
                off = lo
            else:
                hi = 0
                for _ in range(4):
                    hi = (hi << 1) | get_bit()
                off = ((lo & 127) | (hi << 7)) + 128
            off += 1
            if off > len(out):
                raise ValueError("invalid match offset")
            for _ in range(length):
                out.append(out[-off])
        if expected_size is not None and len(out) > expected_size:
            raise ValueError("decoded output too large")
