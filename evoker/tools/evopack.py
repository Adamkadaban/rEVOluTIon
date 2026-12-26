#!/usr/bin/env python3
"""Assemble an EVOKER resident image from prebuilt core and app binaries.

The resident layout is fixed up to APPS_START (runtime, launcher, header,
catalog, persistence/save block). evopack appends the selected app binaries
and display/save-cache regions, then patches the fixed header in the core.
The resident is built core-only on every supported OS: the loader allocates
the 0x1F000 (124 KiB) scratch region lazily on first app launch, so the Python
installer does not need to hold both the installer source and the whole app
RAM region during EVOSETUP. This keeps the installer's single resident
allocation small enough for the memory available while the Python App is
running. On 7.0 the resident core is staged in 16,000-byte chunks (type-15
modules); on 7.1 it is embedded in the source (type-18 builds). This lets the
installer omit unselected apps without needing an ARM toolchain or MicroPython
mpy-cross.

App binaries are EV2I containers (see evimg.py) or legacy raw code. Single-app
archive packages wrap either one behind an 84-byte EVAP prefix: version 2
carries a complete EV2I container, version 1 carries raw code.
"""
from __future__ import annotations

import hashlib
import json
import pathlib
import struct
import sys

TOOLS = pathlib.Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import evimg
import mkdev
import mpypack
import profiles

ROOT = TOOLS.parents[1]
PACKAGE_FORMAT = 1
SUPPORTED_OS = "7.0.0.3996"
SUPPORTED_OS_VERSIONS = profiles.SUPPORTED_OS_VERSIONS
MAX_APPS = 16                       # built-in app offsets fit in the resident header
CATALOG_CAPACITY = 32              # built-in + installable archive apps
CHUNK_SIZE = 16000
APP_IMAGE_MAX = evimg.APP_IMAGE_MAX        # 0x10000: initialized image, or legacy raw code
APP_BSS_MAX = evimg.APP_BSS_MAX            # 0xF000: BSS + heap above the image
APP_SCRATCH_SIZE = evimg.APP_SCRATCH_SIZE  # 0x1F000: trailing resident region for one running app
EV2I_MAGIC = evimg.EV2I_MAGIC
EV2I_HEADER_SIZE = evimg.EV2I_HEADER_SIZE
EV2I_MAX_SIZE = evimg.EV2I_MAX_SIZE        # 0x20020: largest EV2I container
APP_PACKAGE_MAX = evimg.APP_PACKAGE_MAX    # 0x20080: upper bound for one archive payload
APP_SLOTS = tuple(f"evp{chr(ord('a') + i)}" for i in range(16))
APP_MAGIC = b"EVAP"                # installed archive app payload magic
APP_VERSION_RAW = 1                # payload is legacy raw code, entered at offset 0
APP_VERSION_EV2I = 2               # payload is one complete EV2I container

LAUNCHER_OFF = 0x1100
LAUNCHER_MAX = 0xD30               # ends where dynamic.S starts
DYNAMIC_OFF = 0x1E30               # app loader; must end before RESOLVER_OFF
RESOLVER_OFF = 0x2240              # resolver.S
HEADER_OFF = 0x2500
HEADER_SIZE = 0x80
CATALOG_OFF = 0x2580
CATALOG_ENTRY_SIZE = 72
APP_HEADER_SIZE = 12 + CATALOG_ENTRY_SIZE
CATALOG_SIZE = CATALOG_CAPACITY * CATALOG_ENTRY_SIZE
PERSIST_OFF = CATALOG_OFF + CATALOG_SIZE
PERSIST_SIZE = 0x4400
APPS_START = PERSIST_OFF + PERSIST_SIZE
PERSIST_API_CHECKPOINT_OFF = PERSIST_OFF + 0x560   # legacy no-op api_checkpoint
APP_PTRS_OFF = PERSIST_OFF + 0x3F00                # relocated app entry pointers
KEY_DOWN_OFF = PERSIST_OFF + 0x3F40                # key_down.S (held-key check)
SAVE_PS_OFF = PERSIST_OFF + 0x3F80                 # save_ps.S (Protected Storage save slots)
if APP_IMAGE_MAX + APP_BSS_MAX != APP_SCRATCH_SIZE:
    raise RuntimeError("layout error: image/bss/scratch mismatch")
if APP_HEADER_SIZE + EV2I_MAX_SIZE > APP_PACKAGE_MAX:
    raise RuntimeError("layout error: app package bound too small")
if LAUNCHER_OFF + LAUNCHER_MAX != DYNAMIC_OFF:
    raise RuntimeError("layout error: launcher/dynamic mismatch")
if not DYNAMIC_OFF < RESOLVER_OFF < HEADER_OFF:
    raise RuntimeError("layout error: dynamic/resolver/header order")
if HEADER_OFF + HEADER_SIZE != CATALOG_OFF:
    raise RuntimeError("layout error: header/catalog mismatch")
if CATALOG_OFF + CATALOG_SIZE != PERSIST_OFF:
    raise RuntimeError("layout error: catalog/persist mismatch")
if PERSIST_OFF + PERSIST_SIZE != APPS_START:
    raise RuntimeError("layout error: persist/apps mismatch")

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
HDR_APP_OFFSETS = 0x40
META_SIZE = 0xC4
DESC_SIZE = 0x20
ROWS_SIZE = 0x120
SAVE_SIZE = 0x410

POST_INSTALL_OFF = 0xA20
INSTALL_HANDLE_OFF = 0xFD4
INSTALL_MARK_OFF = 0xFD8
ALLOC_RESULTS_OFF = 0x100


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


def is_ev2i(data):
    """Return True if data carries the EV2I magic (it may still be malformed)."""
    return bytes(data[:len(EV2I_MAGIC)]) == EV2I_MAGIC


def validate_ev2i_file(data):
    """Validate that data is exactly one EV2I container and return its metadata."""
    data = bytes(data)
    if len(data) > EV2I_MAX_SIZE:
        raise ValueError(f"EV2I image is too large (max {EV2I_MAX_SIZE} bytes)")
    meta = evimg.validate_ev2i(data)
    fixup_count, fixup_offset = struct.unpack_from("<II", data, 0x14)
    if len(data) != fixup_offset + 4 * fixup_count:
        raise ValueError("EV2I image length does not match its header")
    return meta


def _read_app(package_dir, app):
    """Read a built-in app binary: a valid EV2I container or legacy raw code."""
    data = _read_verified(package_dir, app)
    if not data:
        raise ValueError(f"app binary is empty: {app['id']}")
    if is_ev2i(data):
        try:
            validate_ev2i_file(data)
        except ValueError as exc:
            raise ValueError(f"invalid EV2I app {app['id']}: {exc}") from exc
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
    if len(apps) > MAX_APPS:
        raise ValueError(f"package has too many apps (max {MAX_APPS})")
    seen = set()
    for app in apps:
        if not isinstance(app, dict):
            raise ValueError("package app entry must be an object")
        for key in ("id", "title", "desc", "file"):
            if key not in app:
                raise ValueError("package app entry is incomplete")
        if not isinstance(app["id"], str) or not app["id"].strip():
            raise ValueError("package app id must be a non-empty string")
        if not isinstance(app["file"], str) or not app["file"].strip():
            raise ValueError("package app file must be a non-empty string")
        if app["id"] in seen:
            raise ValueError(f"duplicate app id in package: {app['id']}")
        seen.add(app["id"])
    archive_apps = package.get("archive_apps", [])
    if not isinstance(archive_apps, list) or any(not isinstance(a, str) or not a for a in archive_apps):
        raise ValueError("package archive_apps must be a list of app ids")
    if len(set(archive_apps)) != len(archive_apps):
        raise ValueError("duplicate app id in package archive_apps")
    if not set(archive_apps) <= seen:
        raise ValueError("package archive_apps contains an unknown app id")
    if len(archive_apps) > len(APP_SLOTS):
        raise ValueError(f"package has too many archive apps (max {len(APP_SLOTS)})")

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
        _read_app(package_dir, app)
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
    scale = 2 if _width(title, spacing) * 2 <= 134 else 1
    title = _fit(title, 134 // scale, 15, spacing)
    desc = _fit(desc, 141, 39, spacing)
    icon_value = app.get("icon")
    if not isinstance(icon_value, str):
        icon_value = "00ff81818181ff00"
    try:
        icon = bytes.fromhex(icon_value)[:8]
    except ValueError:
        icon = bytes.fromhex("00ff81818181ff00")
    icon = (icon + b"\0" * 8)[:8]
    name_b = title.encode("ascii") + b"\0" * 16
    desc_b = desc.encode("ascii") + b"\0" * 40
    entry = name_b[:16] + desc_b[:40] + bytes([scale]) + icon + b"\0" * 7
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


def partition_apps(package, selected_ids):
    """Split selected apps into resident built-ins and archive-installed apps."""
    known = {a["id"] for a in package["apps"]}
    selected = list(dict.fromkeys(selected_ids))
    missing = set(selected) - known
    if missing:
        raise ValueError("unknown app(s): " + ", ".join(sorted(missing)))
    if not selected:
        raise ValueError("select at least one app")
    archive_order = [a for a in package.get("archive_apps", [])]
    archive_set = set(archive_order)
    resident_ids = [a for a in selected if a not in archive_set]
    archive_ids = [a for a in archive_order if a in set(selected)]
    if not resident_ids and archive_ids:
        resident_ids = [archive_ids.pop(0)]
    return resident_ids, archive_ids


def compose_resident(package_dir, package, selected_ids, include_scratch=True):
    apps = package["apps"]
    selected_set = set(selected_ids)
    known = {a["id"] for a in apps}
    missing = selected_set - known
    if missing:
        raise ValueError("unknown app(s): " + ", ".join(sorted(missing)))
    if not selected_set:
        raise ValueError("select at least one app")
    selected = [a for a in apps if a["id"] in selected_set]
    if len(selected) > MAX_APPS:
        raise ValueError(f"too many selected apps (max {MAX_APPS})")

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
    offsets = []
    for app in selected:
        data = _read_app(package_dir, app)
        pos = (len(resident) + 7) & ~7
        if pos > len(resident):
            resident.extend(b"\0" * (pos - len(resident)))
        offsets.append(pos)
        resident.extend(data)

    icon_n_off = _append_region(resident, icon_n)
    icon_s_off = _append_region(resident, icon_s)
    meta_off = _append_region(resident, b"\0" * META_SIZE)
    desc_off = _append_region(resident, b"\0" * DESC_SIZE)
    rows_off = _append_region(resident, b"\0" * ROWS_SIZE)
    save_off = _append_region(resident, b"\0" * SAVE_SIZE)
    font_off = _append_region(resident, spacing)
    # Optionally append the inline scratch region. Installers omit it and the
    # loader allocates APP_SCRATCH_SIZE on first app launch. A core-only image
    # must be smaller than that region so the loader does not mistake it for
    # the legacy inline layout.
    cur = (len(resident) + 7) & ~7
    if cur > len(resident):
        resident.extend(b"\0" * (cur - len(resident)))
    if include_scratch:
        resident.extend(b"\0" * APP_SCRATCH_SIZE)
    total = len(resident)
    if not include_scratch and total >= APP_SCRATCH_SIZE:
        raise ValueError(
            f"core-only resident {total:#x} bytes does not fit below the "
            f"{APP_SCRATCH_SIZE:#x}-byte scratch region")

    header = bytearray(HEADER_SIZE)
    struct.pack_into("<II", header, HDR_MAGIC, HEADER_MAGIC, HEADER_VERSION)
    struct.pack_into(
        "<10I",
        header,
        HDR_APP_COUNT,
        len(selected),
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
    for i, off in enumerate(offsets):
        struct.pack_into("<I", header, HDR_APP_OFFSETS + i * 4, off)
    resident[HEADER_OFF:HEADER_OFF + HEADER_SIZE] = header

    for i, app in enumerate(selected):
        entry = _catalog_entry(app, spacing)
        start = CATALOG_OFF + i * CATALOG_ENTRY_SIZE
        resident[start:start + CATALOG_ENTRY_SIZE] = entry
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


def _check_app_payload(version, payload):
    """Validate an EVAP payload for its version; return EV2I metadata or None."""
    if version == APP_VERSION_EV2I:
        return validate_ev2i_file(payload)
    if version != APP_VERSION_RAW:
        raise ValueError(f"unsupported app package version {version}")
    if not payload:
        raise ValueError("app binary is empty")
    if len(payload) > APP_IMAGE_MAX:
        raise ValueError(f"app binary is too large (max {APP_IMAGE_MAX} bytes)")
    if is_ev2i(payload):
        raise ValueError("EV2I image requires app package version 2")
    return None


def pack_app_payload(version, catalog, payload):
    """Join an EVAP prefix, a 72-byte catalog entry, and a validated payload."""
    if len(catalog) != CATALOG_ENTRY_SIZE:
        raise ValueError(f"catalog entry must be {CATALOG_ENTRY_SIZE} bytes")
    _check_app_payload(version, payload)
    return APP_MAGIC + struct.pack("<II", version, len(payload)) + bytes(catalog) + bytes(payload)


def build_app_package(code, title, desc, icon=None, spacing=None):
    """Pack an app binary and its launcher metadata into one installable blob.

    An EV2I container is validated and wrapped as EVAP v2. Anything without
    the EV2I magic is treated as legacy raw code and wrapped as EVAP v1.
    """
    if not isinstance(code, (bytes, bytearray)) or not code:
        raise ValueError("app binary is empty")
    if icon is not None:
        if not isinstance(icon, str) or len(icon) != 16:
            raise ValueError("icon must be 16 hex digits")
        try:
            bytes.fromhex(icon)
        except ValueError as exc:
            raise ValueError("icon must be 16 hex digits") from exc
    if spacing is None:
        spacing = (TOOLS.parents[1] / "api/font_ce_spacing.bin").read_bytes()
    entry = _catalog_entry({"title": title, "desc": desc, "icon": icon}, spacing)
    version = APP_VERSION_EV2I if is_ev2i(code) else APP_VERSION_RAW
    return pack_app_payload(version, entry, code)


def parse_app_package(data):
    """Validate an EVAP v1/v2 package and return its fields.

    Keys: version, catalog (72 bytes), payload (raw code or EV2I bytes), and
    ev2i (metadata from evimg.validate_ev2i, or None for version 1).
    """
    if not isinstance(data, (bytes, bytearray)) or len(data) < APP_HEADER_SIZE:
        raise ValueError("app package is truncated")
    if len(data) > APP_PACKAGE_MAX:
        raise ValueError(f"app package is too large (max {APP_PACKAGE_MAX} bytes)")
    data = bytes(data)
    if data[:4] != APP_MAGIC:
        raise ValueError("app package magic does not match")
    version, payload_len = struct.unpack_from("<II", data, 4)
    if len(data) != APP_HEADER_SIZE + payload_len:
        raise ValueError("app package length does not match its header")
    payload = data[APP_HEADER_SIZE:]
    return {
        "version": version,
        "catalog": data[12:APP_HEADER_SIZE],
        "payload": payload,
        "ev2i": _check_app_payload(version, payload),
    }


def validate_app_package(data):
    """Validate a single-app archive payload (EVAP v1 or v2) and return its bytes."""
    parse_app_package(data)
    return bytes(data)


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


def build_install_payload(package_dir, package, selected_ids, os_version=SUPPORTED_OS):
    module_type = profiles.module_type_for_os(os_version)
    resident_ids, _ = partition_apps(package, selected_ids)
    resident = compose_resident(package_dir, package, resident_ids, include_scratch=False)
    alloc = make_alloc_payload(_read_verified(package_dir, package["alloc"]), len(resident))
    if module_type == 18:
        modules = []
        source = mkdev.build_embedded_source(
            "evosetup", resident, alloc,
            POST_INSTALL_OFF, INSTALL_HANDLE_OFF, INSTALL_MARK_OFF, ALLOC_RESULTS_OFF)
        return resident, modules, source
    chunks = mkdev.chunk_resident(resident, CHUNK_SIZE)
    modules = [(name, mpypack.build_module_bytes(name, chunk, module_type=module_type)) for name, chunk in chunks]
    source = mkdev.build_chunked_source(
        "evosetup", chunks, alloc,
        POST_INSTALL_OFF, INSTALL_HANDLE_OFF, INSTALL_MARK_OFF, ALLOC_RESULTS_OFF)
    return resident, modules, source
