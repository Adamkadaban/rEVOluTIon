#!/usr/bin/env python3
"""Dump the readable TI-84 Evo flash regions over USB.

Leaves the calculator on its home grid, runs a temporary Python dumper, and
captures the framebuffer with overlapping chunks:

* The OS status-bar battery icon and the blinking Python-shell cursor are
  overlaid on the framebuffer after the dumper writes it.
* Chunks are 0x22000 bytes with a 0x11000-byte step, so consecutive chunks
  overlap by 0x11000 bytes (50%).  Every byte in the region is therefore
  present in at least two captures, at framebuffer offsets differing by
  0x11000.
* The first 0x11000 bytes are captured once more with the data shifted by
  0x3000 bytes in the framebuffer.  The overlay mask is disjoint from both
  the overlap step and that shift, so at least one copy of every byte is
  outside the battery/cursor overlays.  Overlapping clean copies are also
  compared for consistency; a mismatch aborts and retries the region.
* A completion header at the end of the framebuffer records the chunk start,
  length, and a per-capture sequence tag, so capture synchronization is
  deterministic and does not depend on sleeps or cursor blink timing.

Only the readable OS/app and platform ranges are dumped; BL1/BL2/secure
regions are protected by TrustZone and are not accessed.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import struct
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import install  # noqa: E402  (reuses the pinned evo_usb downloader/cache)

SCREEN_W = 320
SCREEN_H = 240
SCREEN_BYTES = SCREEN_W * SCREEN_H * 2
FB_SIZE = SCREEN_BYTES
CHUNK = 0x22000
STEP = 0x11000
SHIFT = 0x3000
HEADER_OFF = 0x257F0
MAGIC = b"EVOFLSH1"
DUMPER_B64 = "LenwT6/yCAkA8Cb4gEZB9gBkTEQlaGZo1PgIoO/zEItytgAnt0IG2uhbB+sKASj4AQACN/bnRfLwccDyAgEI6wEDHWBeYOJommAiadpgi/MQiAEgvejwj0P2xVPA8hEDGEcAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAC96PBPcEc="
DUMPER = base64.b64decode(DUMPER_B64)
if len(DUMPER) != 0x2000:
    raise SystemExit("embedded dumper payload has the wrong size")

REGIONS = (
    ("flash_00400000_006ff000.bin", 0x00400000, 0x006FF000),
    ("flash_00100000_00190000.bin", 0x00100000, 0x00190000),
)


def overlay_mask():
    offsets = set()
    for y in range(0, 16):
        for x in range(290, 320):
            off = (y * SCREEN_W + x) * 2
            offsets.add(off)
            offsets.add(off + 1)
    for y in range(0, SCREEN_H):
        for x in range(4, 7):
            off = (y * SCREEN_W + x) * 2
            offsets.add(off)
            offsets.add(off + 1)
    return offsets

MASK = overlay_mask()
MASK_FLAG = bytearray(SCREEN_BYTES)
for _off in MASK:
    MASK_FLAG[_off] = 1


def raw_screen(client):
    raw = client._get_request("hh01/get/hh01/sys/screen")
    try:
        marker = raw.index(0x5A)
    except ValueError as exc:
        raise RuntimeError("screen resource did not contain RGB565 data") from exc
    start = marker + 5
    end = start + SCREEN_BYTES
    if end > len(raw):
        raise RuntimeError("screen resource was truncated")
    return raw[start:end]


def tag_for(seq):
    return b"EV" + struct.pack("<I", seq) + b"SH"


def payload_matches(a, b, shift, length):
    """True if two snapshots agree outside the fixed overlay mask."""
    a_slice = a[shift:shift + length]
    b_slice = b[shift:shift + length]
    if a_slice == b_slice:
        return True
    for j in range(length):
        if a_slice[j] != b_slice[j] and not MASK_FLAG[shift + j]:
            return False
    return True


def wait_chunk(client, start, length, seq, shift=0, timeout=20.0):
    expected = tag_for(seq)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        pix = raw_screen(client)
        got_start, got_len = struct.unpack_from("<II", pix, HEADER_OFF)
        if (got_start == start and got_len == length
                and pix[HEADER_OFF + 8:HEADER_OFF + 16] == expected):
            # Let the display snapshot settle, then require the payload to
            # be stable outside the fixed overlay mask before accepting it.
            time.sleep(0.15)
            settled = raw_screen(client)
            s2, n2 = struct.unpack_from("<II", settled, HEADER_OFF)
            if (s2 == start and n2 == length
                    and settled[HEADER_OFF + 8:HEADER_OFF + 16] == expected
                    and payload_matches(pix, settled, shift, length)):
                return settled
            continue
        time.sleep(0.03)
    raise RuntimeError(
        f"timed out waiting for flash chunk {start:#x} ({length} bytes, "
        f"seq {seq}); leave the calculator on the home grid and try again"
    )


def row0_selected(pix):
    off = (35 * SCREEN_W + 10) * 2
    val = pix[off] | (pix[off + 1] << 8)
    red = (val >> 11) & 0x1F
    blue = val & 0x1F
    return red < 8 and blue > 20


def open_file_manager(client):
    client.send_scancode(31)  # PRGM
    time.sleep(0.35)
    client.send_scancode(26)  # 2: Python App
    time.sleep(1.0)


def select_top_script(client):
    for _ in range(40):
        pix = raw_screen(client)
        if row0_selected(pix):
            return
        client.send_scancode(4)  # UP
        time.sleep(0.12)
    raise RuntimeError(
        "could not select the temporary script in Python File Manager; "
        "leave the calculator on the home grid and try again"
    )


def quit_python(client):
    for sc in (54, 55):  # 2ND + MODE (QUIT)
        client.send_scancode(sc)
        time.sleep(0.25)
    client.send_scancode(9)  # ENTER on the Quit Python dialog
    time.sleep(1.0)


def device_source(start, end):
    return f"""# temporary TI-84 Evo flash dumper (generated by dump_flash.py)
import gc
import ti_system

DUMPER = {DUMPER!r}
CHUNK = {CHUNK}
STEP = {STEP}
START = {start}
END = {end}
SHIFT = {SHIFT}

mv = None
arb = None
items_ptr = 0
fake_data = 0
victim = None
victim_type = 0
FAKE = None


def trigger():
    global mv, arb, items_ptr
    gc.collect()
    ba = bytearray(16)
    mv = memoryview(ba)
    ba.extend(b"A" * 64)
    arb = bytearray(8)
    items_ptr = mv[12] | (mv[13] << 8) | (mv[14] << 16) | (mv[15] << 24)


def set_ptr(addr, length):
    mv[8] = length & 0xff
    mv[9] = (length >> 8) & 0xff
    mv[10] = (length >> 16) & 0xff
    mv[11] = (length >> 24) & 0xff
    mv[12] = addr & 0xff
    mv[13] = (addr >> 8) & 0xff
    mv[14] = (addr >> 16) & 0xff
    mv[15] = (addr >> 24) & 0xff


def read32(addr):
    set_ptr(addr, 4)
    return arb[0] | (arb[1] << 8) | (arb[2] << 16) | (arb[3] << 24)


def write32(addr, v):
    set_ptr(addr, 4)
    arb[0] = v & 0xff
    arb[1] = (v >> 8) & 0xff
    arb[2] = (v >> 16) & 0xff
    arb[3] = (v >> 24) & 0xff


def w32(ba, off, v):
    ba[off] = v & 0xff
    ba[off+1] = (v >> 8) & 0xff
    ba[off+2] = (v >> 16) & 0xff
    ba[off+3] = (v >> 24) & 0xff


def arm():
    global fake_data, victim, victim_type, FAKE
    trigger()
    victim = bytearray(4)
    vh = id(victim)
    victim_type = read32(vh)
    mtt = read32(victim_type)
    fake = bytearray(64)
    fake_data = read32(id(fake) + 12)
    w32(fake, 0x00, mtt)
    FAKE = fake


def run(payload):
    blob = bytearray(len(payload))
    blob[:] = payload
    data = read32(id(blob) + 12)
    w32(FAKE, 0x10, data | 1)
    vh = id(victim)
    write32(vh, fake_data)
    try:
        return victim(), blob
    finally:
        write32(vh, victim_type)


def put_tag(seq):
    blob[0x1e0c] = 0x45  # E
    blob[0x1e0d] = 0x56  # V
    blob[0x1e0e] = seq & 0xff
    blob[0x1e0f] = (seq >> 8) & 0xff
    blob[0x1e10] = (seq >> 16) & 0xff
    blob[0x1e11] = (seq >> 24) & 0xff
    blob[0x1e12] = 0x53  # S
    blob[0x1e13] = 0x48  # H


def emit(start, n, shift, seq):
    put_tag(seq)
    w32(blob, 0x1e00, start)
    w32(blob, 0x1e04, n)
    w32(blob, 0x1e08, shift)
    w32(FAKE, 0x10, blob_data | 1)
    write32(vh, fake_data)
    try:
        victim()
    finally:
        write32(vh, victim_type)
    try:
        ti_system.getKey(1)
    except Exception:
        pass


arm()
blob = bytearray(len(DUMPER))
blob[:] = DUMPER
blob_data = read32(id(blob) + 12)
vh = id(victim)
seq = 0
start = START
while start < END:
    n = CHUNK
    if start + n > END:
        n = END - start
    emit(start, n, 0, seq)
    seq += 1
    start += STEP
n = CHUNK
if START + n > END:
    n = END - START
emit(START, n, SHIFT, seq)
print("FLASHDUMP_DONE")
"""


def upload_script(client, source):
    payload = client.build_payload("aaa", source)
    url = ("hh01/xfr/var?name=" + client.url_encode_name("aaa")
           + "&type=15&memtarget=0&policy=1")
    client._put_request(url, payload)


def run_pass(client, start, end):
    upload_script(client, device_source(start, end))
    open_file_manager(client)
    select_top_script(client)
    client.send_scancode(53)  # F1: RUN
    chunks = []
    seq = 0
    off = start
    while off < end:
        n = min(CHUNK, end - off)
        pix = wait_chunk(client, off, n, seq, 0)
        chunks.append((off, n, 0, bytes(pix[:n])))
        client.send_scancode(9)  # ENTER: advance to next chunk
        seq += 1
        off += STEP
    n0 = min(CHUNK, end - start)
    pix = wait_chunk(client, start, n0, seq, SHIFT)
    chunks.append((start, n0, SHIFT, bytes(pix[SHIFT:SHIFT + n0])))
    client.send_scancode(9)  # ENTER: finish the shifted first chunk
    time.sleep(0.4)
    quit_python(client)
    return chunks


def reconstruct(chunks, start, end):
    length = end - start
    normal = [c for c in chunks if c[2] == 0]
    shifted = [c for c in chunks if c[2] != 0]
    shifted_len = min(CHUNK, end - start)
    if (len(shifted) != 1 or shifted[0][0] != start
            or shifted[0][1] != shifted_len
            or shifted[0][2] != SHIFT or len(shifted[0][3]) != shifted_len):
        raise RuntimeError("missing or malformed shifted first chunk")
    shifted_data = shifted[0][3]

    expected = 0
    off = start
    while off < end:
        if expected >= len(normal):
            raise RuntimeError("missing normal chunk")
        cs, cn, _, data = normal[expected]
        n = min(CHUNK, end - off)
        if cs != off or cn != n or len(data) != n:
            raise RuntimeError(
                f"chunk layout mismatch at {off:#x}: got start={cs:#x} "
                f"len={cn:#x} data={len(data):#x}, expected len={n:#x}")
        expected += 1
        off += STEP
    if len(normal) != expected:
        raise RuntimeError("unexpected extra normal chunk")

    out = bytearray(length)
    k = 0
    off_in_chunk = 0
    for i in range(length):
        found = False
        val = 0
        data = normal[k][3]
        if not MASK_FLAG[off_in_chunk]:
            val = data[off_in_chunk]
            found = True
        if k >= 1:
            poff = off_in_chunk + STEP
            if not MASK_FLAG[poff]:
                v = normal[k - 1][3][poff]
                if not found:
                    val = v
                    found = True
                elif v != val:
                    raise RuntimeError(
                        f"overlap mismatch at {start + i:#x}: "
                        f"chunk {k - 1} has {v:#04x}, chunk {k} has {val:#04x}")
        if i < len(shifted_data):
            soff = SHIFT + i
            if not MASK_FLAG[soff]:
                v = shifted_data[i]
                if not found:
                    val = v
                    found = True
                elif v != val:
                    raise RuntimeError(
                        f"shifted overlap mismatch at {start + i:#x}: "
                        f"normal has {val:#04x}, shifted has {v:#04x}")
        if not found:
            raise RuntimeError(f"no clean capture for {start + i:#x}")
        out[i] = val
        off_in_chunk += 1
        if off_in_chunk == STEP:
            off_in_chunk = 0
            k += 1
    return bytes(out)


def dump_region(client, start, end, retries=2):
    last_exc = None
    for attempt in range(retries + 1):
        chunks = run_pass(client, start, end)
        try:
            return reconstruct(chunks, start, end), chunks
        except RuntimeError as exc:
            last_exc = exc
            if attempt < retries:
                print(f"  capture check failed ({exc}); retrying ...",
                      flush=True)
    raise last_exc


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=Path("evo-flash-dump"),
                        help="directory for the dump files and manifest")
    args = parser.parse_args(argv)
    try:
        install.init_usb_client()
        client = install.evo_usb
        info = client.get_device_info()
    except Exception as exc:
        print(f"USB setup failed: {exc}", file=sys.stderr)
        return 1
    out_dir = args.output_dir
    out_dir.mkdir(parents=True, exist_ok=True)
    manifest = {
        "device": info,
        "chunk_size": CHUNK,
        "overlap_step": STEP,
        "overlap_bytes": CHUNK - STEP,
        "overlay_shift": SHIFT,
        "overlay_mask": {
            "battery": {"x": [290, 319], "y": [0, 15]},
            "cursor": {"x": [4, 6], "y": [0, SCREEN_H - 1]},
        },
        "ranges": [],
    }
    print(f"Device: OS {info.get('pkg-version')} BL2 {info.get('bl2-version')} "
          f"BSP {info.get('bsp-version')}")
    print(f"Chunks: {CHUNK:#x} bytes, step {STEP:#x} "
          f"(overlap {CHUNK - STEP:#x}), shifted first chunk +{SHIFT:#x}")
    try:
        for filename, start, end in REGIONS:
            print(f"Dumping {start:#010x}..{end:#010x} ...", flush=True)
            data, chunks = dump_region(client, start, end)
            path = out_dir / filename
            path.write_bytes(data)
            digest = hashlib.sha256(data).hexdigest()
            manifest["ranges"].append({
                "file": filename, "start": start, "end": end,
                "size": len(data), "sha256": digest,
                "captures": len(chunks),
            })
            print(f"  {path} ({len(data)} bytes, {len(chunks)} captures) "
                  f"sha256={digest}")
        try:
            client.delete_variable("AAA", 15)
        except Exception:
            pass
    except Exception as exc:
        print(f"Dump failed: {exc}", file=sys.stderr)
        return 1
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Wrote {out_dir / 'manifest.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
