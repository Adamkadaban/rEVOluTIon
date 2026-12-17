#!/usr/bin/env python3
"""Compile a binary payload into an Evo type-15 MPY AppVar (.8xpy2).

The compiled module exposes one `bytes` constant named DATA. Compiled MPY
constants store raw bytes (no base64 expansion) and the Evo Python runtime
finds RAM type-15 AppVars by module name on `import`, so large installer
payloads can be staged as several small modules via `send-appvar`.
"""
import pathlib, struct

ROOT = pathlib.Path(__file__).resolve().parents[2]

# Byte-for-byte MPY v5 header and raw-code prefix for MicroPython v1.12
# module `DATA = b'...'` saved with source name `evo.py`. The constant object
# is serialized last as type 'b', big-endian base-128 length, raw bytes.
_MPY_DATA_PREFIX = bytes.fromhex(
    "4d05031f" "20" "38" "000a0007" "0c65766f2e7079" "0023001608444154415163010062"
)

class _PackHelpers:
    @staticmethod
    def cbor_text(s):
        b = s.encode()
        return bytes([0x60 | len(b)]) + b

    @staticmethod
    def cbor_uint(n):
        if n < 24:
            return bytes([n])
        if n < 256:
            return bytes([0x18, n])
        return b'\x19' + struct.pack('>H', n)

    @staticmethod
    def cbor_bytes(data):
        n = len(data)
        if n < 24:
            hdr = bytes([0x40 | n])
        elif n < 256:
            hdr = bytes([0x58, n])
        else:
            hdr = b'\x59' + struct.pack('>H', n)
        return hdr + data

    @staticmethod
    def token_encode_name(name):
        out = bytearray()
        for c in name.lower():
            out += bytes([ord(c) - ord('a'), 0xE8])
        return bytes(out)

    @staticmethod
    def evo_checksum(body):
        if len(body) < 3:
            return 0
        adjusted = len(body) - 3
        word_count = adjusted >> 1
        if adjusted & 1 and word_count > 0:
            word_count -= 1
        checksum = 0
        for i in range(word_count):
            checksum ^= body[i * 2] | (body[i * 2 + 1] << 8)
        return checksum & 0xFFFF

def _usb():
    return _PackHelpers()

def _section(kind, payload):
    return len(payload).to_bytes(3, 'little') + bytes([kind]) + payload + b'\0'

def wrap_type15(name, mpy, usb):
    name_b = name.encode('ascii')
    inner_sections = _section(0, name_b) + _section(2, mpy)
    inner = b'\x13\x02\xd8\x20' + struct.pack('<I', 8 + len(inner_sections)) + inner_sections
    body = (
        b'\xbf' + usb.cbor_text('metaData') + b'\xbf'
        + usb.cbor_text('type') + usb.cbor_uint(15)
        + usb.cbor_text('version') + usb.cbor_uint(1)
        + usb.cbor_text('name') + usb.cbor_bytes(usb.token_encode_name(name)) + b'\xff'
        + usb.cbor_text('version') + usb.cbor_uint(1)
        + usb.cbor_text('size') + usb.cbor_uint(len(inner))
        + usb.cbor_text('data') + usb.cbor_bytes(inner) + b'\xff'
    )
    return body + usb.evo_checksum(body).to_bytes(2, 'big')

def wrap_type18(name, mpy, usb):
    name_b = name.encode('ascii')
    inner_sections = _section(0, name_b) + _section(2, mpy)
    inner = b'\x13\x02\xd8\x20' + struct.pack('<I', 8 + len(inner_sections)) + inner_sections
    body = (
        b'\xbf' + usb.cbor_text('metaData') + b'\xbf'
        + usb.cbor_text('type') + usb.cbor_uint(18)
        + usb.cbor_text('version') + usb.cbor_uint(1)
        + usb.cbor_text('flags') + usb.cbor_uint(1)
        + usb.cbor_text('name') + usb.cbor_bytes(usb.token_encode_name(name) + b'\0\0') + b'\xff'
        + usb.cbor_text('version') + usb.cbor_uint(1)
        + usb.cbor_text('size') + usb.cbor_uint(len(inner))
        + usb.cbor_text('data') + usb.cbor_bytes(inner) + b'\xff'
    )
    return body + usb.evo_checksum(body).to_bytes(2, 'big')

def _mpy_uint(n):
    groups = [n & 0x7f]
    n >>= 7
    while n:
        groups.append(0x80 | (n & 0x7f))
        n >>= 7
    return bytes(reversed(groups))


def build_mpy_data(data):
    return _MPY_DATA_PREFIX + _mpy_uint(len(data)) + bytes(data)


def build_module_bytes(name, data, module_type=15):
    mpy_bytes = build_mpy_data(data)
    if module_type == 15:
        return wrap_type15(name, mpy_bytes, _usb())
    if module_type == 18:
        return wrap_type18(name, mpy_bytes, _usb())
    raise ValueError(f"unsupported module container type {module_type}")


def build_module(out_path, name, data, module_type=15):
    wrapper = build_module_bytes(name, data, module_type)
    pathlib.Path(out_path).write_bytes(wrapper)
    return len(build_mpy_data(data)), len(wrapper)
