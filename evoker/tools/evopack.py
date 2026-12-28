#!/usr/bin/env python3
"""Assemble the EVOKER resident image and pack apps.

The resident is the prebuilt core (runtime, launcher, app loader, persistence)
plus display and save-cache regions; compose_resident patches its fixed header.
On 7.0 it is staged in 16,000-byte chunks (type-15 modules); on 7.1 it is
embedded in the EVOSETUP source (type-18 builds). The installing computer needs
neither an ARM toolchain nor mpy-cross.

Apps are not part of it. Each one is an archive file: a prefix with its
launcher entry, a 16x16 icon (icons.py) and its image (evimg.py).
"""
from __future__ import annotations

import hashlib
import json
import pathlib
import re
import struct
import sys

TOOLS = pathlib.Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import evimg
import icons
import mkdev
import mpypack
import profiles

ROOT = TOOLS.parents[1]
PACKAGE_FORMAT = 2
SUPPORTED_OS = "7.0.0.3996"
SUPPORTED_OS_VERSIONS = profiles.SUPPORTED_OS_VERSIONS
VERSION_MAX = 15
CATALOG_CAPACITY = 32              # most apps the launcher lists
CHUNK_SIZE = 16000
SETUP_MARK = "# EVOKER 2"          # first line of EVOSETUP; older versions have no mark
APP_MAGIC = b"EVAP"
APP_VERSION = 4                    # EVOKER asks to rebuild apps with another version

APP_LOADER_OFF = 0x1100            # app_loader.c
APP_LOADER_MAX = 0x1140            # ends where resolver.S starts
RESOLVER_OFF = 0x2240              # resolver.S
HEADER_OFF = 0x2500
HEADER_SIZE = 0x80
CATALOG_OFF = 0x2580
CATALOG_ENTRY_SIZE = 72
TITLE_WIDTH = 166                  # pixels for a title in the launcher's list
APP_HEADER_SIZE = 12 + CATALOG_ENTRY_SIZE + icons.BYTES
CATALOG_SIZE = CATALOG_CAPACITY * CATALOG_ENTRY_SIZE
PERSIST_OFF = CATALOG_OFF + CATALOG_SIZE
PERSIST_SIZE = 0x4400
LAUNCHER_OFF = PERSIST_OFF + PERSIST_SIZE     # launcher.c
LAUNCHER_MAX = 0x2800
APPS_START = LAUNCHER_OFF + LAUNCHER_MAX      # end of the core
PERSIST_API_CHECKPOINT_OFF = PERSIST_OFF + 0x560   # legacy no-op api_checkpoint
APP_PTRS_OFF = PERSIST_OFF + 0x3F00                # relocated app entry pointers
KEY_DOWN_OFF = PERSIST_OFF + 0x3F40                # key_down.S (held-key check)
SAVE_PS_OFF = PERSIST_OFF + 0x3F80                 # save_ps.S (Protected Storage save slots)
if APP_LOADER_OFF + APP_LOADER_MAX != RESOLVER_OFF:
    raise RuntimeError("layout error: app loader/resolver mismatch")
if HEADER_OFF + HEADER_SIZE != CATALOG_OFF:
    raise RuntimeError("layout error: header/catalog mismatch")
if CATALOG_OFF + CATALOG_SIZE != PERSIST_OFF:
    raise RuntimeError("layout error: catalog/persist mismatch")

HEADER_MAGIC = 0x31564F52  # 'RVO1'
HEADER_VERSION = 1
HDR_MAGIC = 0
HDR_VERSION = 4
HDR_APP_COUNT = 8
HDR_ICON_N_OFF = 12
HDR_ICON_S_OFF = 16
HDR_META_OFF = 20
HDR_DESC_OFF = 24
HDR_ROWS_OFF = 28
HDR_SAVE_OFF = 32
HDR_FONT_SPACING_OFF = 36
HDR_TOTAL_SIZE = 40
HDR_APPS_START = 44
META_SIZE = 0xC4
DESC_SIZE = 0x20
ROWS_SIZE = 0x120
SAVE_SIZE = 0x410

POST_INSTALL_OFF = 0xA20
INSTALL_HANDLE_OFF = 0xFD4
INSTALL_MARK_OFF = 0xFD8
ALLOC_RESULTS_OFF = 0x100


def is_release_version(version):
    return (isinstance(version, str) and len(version) <= VERSION_MAX and
            re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+(?:[-+][0-9A-Za-z.-]+)?", version) is not None)


def is_file_name(name):
    """Archive file names have 1 to 8 letters or digits and start with a letter."""
    return bool(re.fullmatch(r"[A-Za-z][A-Za-z0-9]{0,7}", name))


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def align4(value):
    return (value + 3) & ~3


def _safe_path(package_dir, rel):
    base = pathlib.Path(package_dir).resolve()
    target = (base / rel).resolve()
    if base != target and base not in target.parents:
        raise ValueError(f"package path escapes package directory: {rel}")
    return target


def _read_verified(package_dir, entry):
    if not isinstance(entry, dict) or not isinstance(entry.get("file"), str):
        raise ValueError("invalid package entry")
    rel = entry["file"]
    expected = entry.get("sha256")
    if not isinstance(expected, str):
        raise ValueError(f"missing sha256 for {rel}")
    try:
        data = _safe_path(package_dir, rel).read_bytes()
    except OSError as exc:
        raise ValueError(f"missing package file: {rel}") from exc
    if sha256_bytes(data) != expected:
        raise ValueError(f"integrity check failed for {rel}")
    if "size" in entry:
        size = entry["size"]
        if not isinstance(size, int) or isinstance(size, bool) or size != len(data):
            raise ValueError(f"size check failed for {rel}")
    return data




def load_package(package_dir):
    package_dir = pathlib.Path(package_dir)
    manifest = package_dir / "package.json"
    if not manifest.is_file():
        raise ValueError("installer package is missing from jailbreak/")
    try:
        package = json.loads(manifest.read_text())
    except (OSError, ValueError) as exc:
        raise ValueError(f"could not read package manifest: {exc}") from exc
    if not isinstance(package, dict):
        raise ValueError("package manifest must be an object")
    if package.get("format") != PACKAGE_FORMAT:
        raise ValueError("unsupported installer package format")
    if "version" in package and not is_release_version(package["version"]):
        raise ValueError("invalid installer package version")
    os_value = package.get("os")
    if isinstance(os_value, str):
        os_values = [os_value]
    elif isinstance(os_value, list) and os_value and all(isinstance(v, str) for v in os_value):
        os_values = os_value
    else:
        os_values = []
    if not os_values or any(v not in SUPPORTED_OS_VERSIONS for v in os_values):
        raise ValueError(
            f"package targets unsupported OS {os_value!r}, expected one of {SUPPORTED_OS_VERSIONS}"
        )
    for key in ("core", "alloc", "assets", "apps"):
        if key not in package:
            raise ValueError(f"package is missing {key}")
    assets = package["assets"]
    if not isinstance(assets, dict):
        raise ValueError("package assets must be an object")
    for asset in ("icon_n", "icon_s", "font_spacing"):
        if asset not in assets:
            raise ValueError(f"package is missing asset {asset}")
    apps = package["apps"]
    if not isinstance(apps, list):
        raise ValueError("package apps must be a list")
    if not apps:
        raise ValueError("package contains no apps")
    if len(apps) > CATALOG_CAPACITY:
        raise ValueError(f"package has too many apps (max {CATALOG_CAPACITY})")
    seen = set()
    for app in apps:
        if not isinstance(app, dict):
            raise ValueError("package app entry must be an object")
        for key in ("id", "title", "desc", "file"):
            if key not in app:
                raise ValueError("package app entry is incomplete")
        if not isinstance(app["id"], str) or not is_file_name(app["id"]):
            raise ValueError("package app id must be a file name (1 to 8 letters or digits)")
        if not isinstance(app["file"], str) or not app["file"].strip():
            raise ValueError("package app file must be a non-empty string")
        if app["id"] in seen:
            raise ValueError(f"duplicate app id in package: {app['id']}")
        seen.add(app["id"])
    if "doom" in package:
        validate_app_package(_read_verified(package_dir, package["doom"]))

    core = _read_verified(package_dir, package["core"])
    if len(core) != APPS_START:
        raise ValueError(f"core image must be {APPS_START:#x} bytes, got {len(core):#x}")
    _read_verified(package_dir, package["alloc"])
    icon_n = _read_verified(package_dir, assets["icon_n"])
    icon_s = _read_verified(package_dir, assets["icon_s"])
    spacing = _read_verified(package_dir, assets["font_spacing"])
    if not icon_n or not icon_s:
        raise ValueError("package icon asset is empty")
    if len(spacing) < 95:
        raise ValueError("font spacing table must be at least 95 bytes")
    for app in apps:
        validate_app_package(_read_verified(package_dir, app))
    return package


def _label(text):
    return "".join(c if " " <= c <= "~" else "?" for c in text)


def _width(text, spacing):
    return sum(spacing[ord(c) - 32] for c in text)


def _fit(text, limit, max_chars, spacing):
    if max_chars < 3:
        return text[:max_chars]
    if len(text) <= max_chars and _width(text, spacing) <= limit:
        return text
    used = _width("...", spacing)
    out = []
    for c in text[:max_chars - 3]:
        width = spacing[ord(c) - 32]
        if used + width > limit:
            break
        used += width
        out.append(c)
    return "".join(out) + "..."


def _catalog_entry(app, spacing):
    title = _label(str(app.get("title", "")))
    desc = _label(str(app.get("desc", "")))
    scale = 2 if _width(title, spacing) * 2 <= TITLE_WIDTH else 1
    title = _fit(title, TITLE_WIDTH // scale, 15, spacing)
    desc = _fit(desc, 10 ** 6, 39, spacing)
    files = str(app.get("files") or "").upper()
    if files and not is_file_name(files):
        raise ValueError("the files prefix has 1 to 8 letters or digits and starts with a letter")
    name_b = title.encode("ascii") + b"\0" * 16
    desc_b = desc.encode("ascii") + b"\0" * 40
    entry = name_b[:16] + desc_b[:40] + bytes([scale]) + files.encode().ljust(8, b"\0") + b"\0" * 7
    if len(entry) != CATALOG_ENTRY_SIZE:
        raise RuntimeError("catalog entry size mismatch")
    return entry


def _append_region(resident, data):
    cur = align4(len(resident))
    if cur > len(resident):
        resident.extend(b"\0" * (cur - len(resident)))
    offset = cur
    resident.extend(data)
    return offset


def compose_resident(package_dir, package):
    core = _read_verified(package_dir, package["core"])
    if len(core) != APPS_START:
        raise ValueError(f"core image must be {APPS_START:#x} bytes, got {len(core):#x}")
    assets = package["assets"]
    icon_n = _read_verified(package_dir, assets["icon_n"])
    icon_s = _read_verified(package_dir, assets["icon_s"])
    spacing = _read_verified(package_dir, assets["font_spacing"])
    if len(spacing) < 95:
        raise ValueError("font spacing table must be at least 95 bytes")
    if not icon_n or not icon_s:
        raise ValueError("package icon asset is empty")

    resident = bytearray(core)
    icon_n_off = _append_region(resident, icon_n)
    icon_s_off = _append_region(resident, icon_s)
    meta_off = _append_region(resident, b"\0" * META_SIZE)
    desc_off = _append_region(resident, b"\0" * DESC_SIZE)
    rows_off = _append_region(resident, b"\0" * ROWS_SIZE)
    save_off = _append_region(resident, b"\0" * SAVE_SIZE)
    font_off = _append_region(resident, spacing)
    resident.extend(bytes(-len(resident) % 8))
    total = len(resident)

    header = bytearray(HEADER_SIZE)
    struct.pack_into("<II", header, HDR_MAGIC, HEADER_MAGIC, HEADER_VERSION)
    struct.pack_into(
        "<10I",
        header,
        HDR_APP_COUNT,
        0,                          # the app loader counts apps
        icon_n_off,
        icon_s_off,
        meta_off,
        desc_off,
        rows_off,
        save_off,
        font_off,
        total,
        APPS_START,
    )
    resident[HEADER_OFF:HEADER_OFF + HEADER_SIZE] = header

    return bytes(resident)


def _encode_movw(rd, imm16):
    imm16 &= 0xFFFF
    i = (imm16 >> 11) & 1
    imm4 = (imm16 >> 12) & 0xF
    imm3 = (imm16 >> 8) & 0x7
    imm8 = imm16 & 0xFF
    hw1 = 0xF240 | (i << 10) | imm4
    hw2 = (imm3 << 12) | ((rd & 0xF) << 8) | imm8
    return hw1, hw2


def _encode_movt(rd, imm16):
    hw1, hw2 = _encode_movw(rd, imm16)
    return (hw1 & ~0x80) | 0x80, hw2


def build_app_package(image, title, desc, icon=None, spacing=None, files=None):
    """Pack an app image and its launcher entry into one installable file.

    `icon` is a PNG file or 16 hex digits. `files` starts the names of the app's
    data files, which EVOKER deletes together with the app.
    """
    try:
        evimg.validate(bytes(image))
    except ValueError as exc:
        raise ValueError(f"not an EVOKER app: {exc}") from exc
    pixels = icons.load(icon)
    if spacing is None:
        spacing = (TOOLS.parents[1] / "api/font_ce_spacing.bin").read_bytes()
    entry = _catalog_entry({"title": title, "desc": desc, "files": files}, spacing)
    return APP_MAGIC + struct.pack("<II", APP_VERSION, len(image)) + entry + pixels + bytes(image)


def validate_app_package(data):
    """Check an installable app file and return its bytes."""
    data = bytes(data)
    if len(data) < APP_HEADER_SIZE or data[:4] != APP_MAGIC:
        raise ValueError("not an EVOKER app file")
    version, size = struct.unpack_from("<II", data, 4)
    if version != APP_VERSION:
        raise ValueError("app was built with another version of the SDK; build it again")
    if len(data) != APP_HEADER_SIZE + size:
        raise ValueError("app file length does not match its header")
    evimg.validate(data[APP_HEADER_SIZE:])
    return data


def make_alloc_payload(template, total_size):
    """Patch the stage-1 allocator size immediate to the composed resident size."""
    if not 0 < total_size <= 0xFFFFFFFF:
        raise ValueError("invalid resident size")
    if not isinstance(template, (bytes, bytearray)) or len(template) < ALLOC_RESULTS_OFF + 8:
        raise ValueError("alloc payload template is truncated")
    b = bytearray(template)
    # alloc_payload.S: `movw r1, #:lower16:TOTAL` at 0x84, `movt r1, ...` at 0x88.
    expected = struct.pack(
        "<HHHH",
        *_encode_movw(1, APPS_START & 0xFFFF),
        *_encode_movt(1, (APPS_START >> 16) & 0xFFFF),
    )
    if bytes(b[0x84:0x8C]) != expected:
        raise ValueError("unexpected alloc payload template")
    struct.pack_into("<HH", b, 0x84, *_encode_movw(1, total_size & 0xFFFF))
    struct.pack_into("<HH", b, 0x88, *_encode_movt(1, (total_size >> 16) & 0xFFFF))
    return bytes(b)


def build_install_payload(package_dir, package, os_version=SUPPORTED_OS):
    module_type = profiles.module_type_for_os(os_version)
    resident = compose_resident(package_dir, package)
    mark = SETUP_MARK + "\n"
    alloc = make_alloc_payload(_read_verified(package_dir, package["alloc"]), len(resident))
    if module_type == 18:
        modules = []
        source = mark + mkdev.build_embedded_source(
            "evosetup", resident, alloc,
            POST_INSTALL_OFF, INSTALL_HANDLE_OFF, INSTALL_MARK_OFF, ALLOC_RESULTS_OFF)
        return resident, modules, source
    chunks = mkdev.chunk_resident(resident, CHUNK_SIZE)
    modules = [(name, mpypack.build_module_bytes(name, chunk, module_type=module_type)) for name, chunk in chunks]
    source = mark + mkdev.build_chunked_source(
        "evosetup", chunks, alloc,
        POST_INSTALL_OFF, INSTALL_HANDLE_OFF, INSTALL_MARK_OFF, ALLOC_RESULTS_OFF)
    return resident, modules, source
