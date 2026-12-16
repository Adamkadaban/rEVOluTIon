#!/usr/bin/env python3
"""Compile a binary payload into an Evo type-15 MPY AppVar (.8xpy2).

The compiled module exposes one `bytes` constant named DATA. Compiled MPY
constants store raw bytes (no base64 expansion) and the Evo Python runtime
finds RAM type-15 AppVars by module name on `import`, so large installer
payloads can be staged as several small modules via `send-appvar`.
"""
import os, pathlib, shutil, struct, subprocess, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
MPY_CROSS = pathlib.Path(os.environ.get('MPY_CROSS') or shutil.which('mpy-cross')
                         or (pathlib.Path(__file__).resolve().parent / 'mpy-cross'))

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

def build_module(out_path, name, data):
    out_path = pathlib.Path(out_path)
    with tempfile.TemporaryDirectory(prefix='evompydata_') as td:
        src = pathlib.Path(td) / f'{name}.py'
        mpy = pathlib.Path(td) / f'{name}.mpy'
        # repr() yields a valid Python bytes literal; compiled constant is raw.
        src.write_text('DATA = ' + repr(bytes(data)) + '\n', encoding='ascii')
        if not pathlib.Path(MPY_CROSS).exists():
            raise RuntimeError('mpy-cross not found; set MPY_CROSS or install it in PATH')
        subprocess.run([str(MPY_CROSS), '-mcache-lookup-bc', '-o', str(mpy), str(src)], check=True)
        mpy_bytes = mpy.read_bytes()
    if mpy_bytes[:4] != b'\x4d\x05\x03\x1f':
        raise RuntimeError(f'unexpected MPY header {mpy_bytes[:4].hex()}')
    usb = _usb()
    wrapper = wrap_type15(name, mpy_bytes, usb)
    out_path.write_bytes(wrapper)
    return len(mpy_bytes), len(wrapper)
