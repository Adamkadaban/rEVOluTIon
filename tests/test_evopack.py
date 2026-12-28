import base64
import hashlib
import json
import math
import pathlib
import re
import struct
import sys
import tempfile
import unittest
import zlib
from unittest import mock

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))

import evimg  # noqa: E402
import evopack  # noqa: E402
import icons  # noqa: E402
import mpypack  # noqa: E402
import pack_app  # noqa: E402

ALLOC_TEMPLATE_SENTINEL = struct.pack(
    "<HHHH", *evopack._encode_movw(1, evopack.APPS_START), *evopack._encode_movt(1, 0))
MPY_REFERENCE = {
    0: (32, "dfc9bb46c1c74859be39f563c7f0270ceb35f225f3d9f6dc97cc196a76fe3984"),
    1: (33, "29c148ded8c64d6ef2126d3f1852536a6448f12e14f238d9688265bf4796b8ee"),
    127: (159, "9aa08c729327da96ceb2028962b68762b81656832edac09aacb0d0a10ae3f6bb"),
    128: (161, "fe1b714c24b8cc02e5205b95aebff239845e48c5341bd618173e50571bc73cfa"),
    200: (233, "8ab40ea1eef4f64d59e2f58f5b88d4fc5f8162d66bbe92fa9414cfb252f1a94d"),
    3184: (3217, "e1eff072f8d3a8fd8e548e7731a05ed2576365c7ce241e4486fbf5a69d9c2751"),
    16000: (16033, "5009d0fceb3455b616ad53efcc7ae4e77542f8167640bc52317f98b506584f64"),
}


def make_image(text=bytes(range(64)), data=bytes(8), bss=16, relocs=(), flags=0):
    """A minimal app image. `relocs` are offsets of RAM words that hold addresses."""
    ram = bytearray(data)
    for off in relocs:
        struct.pack_into("<I", ram, off, evimg.TEXT_LINK)
    header = evimg.HEADER.pack(evimg.MAGIC, evimg.VERSION, evimg.HEADER_SIZE, len(text), len(ram),
                               bss, 0, 0x1000, 0, 0, len(relocs), flags)
    return header + text + bytes(ram) + struct.pack(f"<{len(relocs)}I", *relocs)


def write_entry(root, rel, data):
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return {"file": rel, "sha256": hashlib.sha256(data).hexdigest()}


def make_package(root, apps=None):
    root = pathlib.Path(root)
    apps = apps or [
        {"id": "alpha", "title": "ALPHA", "desc": "First app", "icon": "00ff81818181ff00"},
        {"id": "beta", "title": "BETA", "desc": "Second app", "icon": "aa55aa55aa55aa55"},
        {"id": "gamma", "title": "GAMMA", "desc": "Third app", "icon": "0c0c3c3cf3f3ffff"},
    ]
    core = bytes((i * 7 + 3) & 0xFF for i in range(evopack.APPS_START))
    alloc = bytearray(0x120)
    alloc[0x84:0x8C] = ALLOC_TEMPLATE_SENTINEL
    assets = {
        "icon_n": write_entry(root, "assets/icon_n.bin", b"\x11" * 314),
        "icon_s": write_entry(root, "assets/icon_s.bin", b"\x22" * 312),
        "font_spacing": write_entry(root, "assets/font_spacing.bin", bytes([8] * 95)),
    }
    app_entries = []
    for i, app in enumerate(apps):
        data = evopack.build_app_package(
            make_image(bytes((i * 31 + j * 5) & 0xFF for j in range(40 + i * 16))),
            app["title"], app["desc"], app["icon"])
        entry = {"id": app["id"], "title": app["title"], "desc": app["desc"],
                 "icon": app.get("icon", "00ff81818181ff00")}
        entry.update(write_entry(root, f"apps/{app['id']}.evapp", data))
        app_entries.append(entry)
    package = {
        "format": evopack.PACKAGE_FORMAT,
        "os": evopack.SUPPORTED_OS,
        "core": write_entry(root, "core.bin", core),
        "alloc": write_entry(root, "alloc_payload.bin", bytes(alloc)),
        "assets": assets,
        "apps": app_entries,
    }
    (root / "package.json").write_text(json.dumps(package))
    return package


class ComposeTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)
        self.package = make_package(self.root)

    def tearDown(self):
        self._tmp.cleanup()

    def test_load_package(self):
        package = evopack.load_package(self.root)
        self.assertEqual([a["id"] for a in package["apps"]], ["alpha", "beta", "gamma"])

    def test_release_version_is_optional_and_checked_when_present(self):
        for version in (None, "v2.2.0", "v2.3.0-rc.1", "v2.3.0+build.1"):
            with self.subTest(version=version):
                package = dict(self.package)
                if version is not None:
                    package["version"] = version
                (self.root / "package.json").write_text(json.dumps(package))
                self.assertEqual(evopack.load_package(self.root).get("version"), version)
        for version in ("2.2.0", "v2.2", "v2.2.0-very-long-suffix", 2):
            with self.subTest(version=version), self.assertRaisesRegex(ValueError, "version"):
                (self.root / "package.json").write_text(json.dumps(dict(self.package, version=version)))
                evopack.load_package(self.root)

    def test_resident_layout(self):
        resident = evopack.compose_resident(self.root, self.package)
        fields = struct.unpack_from("<II10I", resident, evopack.HEADER_OFF)
        icon_n, icon_s, meta, desc, rows, save, font, total, core_end = fields[3:]
        self.assertEqual(fields[:3], (evopack.HEADER_MAGIC, 1, 0))
        self.assertEqual((total, core_end), (len(resident), evopack.APPS_START))
        self.assertEqual(len(resident) % 8, 0)
        self.assertEqual(resident[icon_n:icon_n + 314], (self.root / "assets/icon_n.bin").read_bytes())
        self.assertEqual(resident[icon_s:icon_s + 312], (self.root / "assets/icon_s.bin").read_bytes())
        self.assertEqual(resident[font:font + 95], (self.root / "assets/font_spacing.bin").read_bytes())
        for start, size in ((meta, evopack.META_SIZE), (desc, evopack.DESC_SIZE),
                            (rows, evopack.ROWS_SIZE), (save, evopack.SAVE_SIZE)):
            self.assertGreaterEqual(start, evopack.APPS_START)
            self.assertEqual(resident[start:start + size], bytes(size))

    def test_launcher_entry_text(self):
        spacing = (self.root / "assets/font_spacing.bin").read_bytes()
        entry = evopack._catalog_entry({"title": "A" * 30, "files": "save",
                                        "desc": "Very long description that should be shortened"}, spacing)
        self.assertEqual(len(entry), evopack.CATALOG_ENTRY_SIZE)
        self.assertLessEqual(len(entry[:16].rstrip(b"\0")), 15)
        self.assertTrue(entry[16:56].rstrip(b"\0").endswith(b"..."))
        self.assertEqual(entry[56:65], b"\1SAVE\0\0\0\0")
        with self.assertRaisesRegex(ValueError, "prefix"):
            evopack._catalog_entry({"title": "A", "files": "MY-SAVES"}, spacing)
        spacing = bytes([1] * 95)
        self.assertEqual(evopack._fit("ABCDEFGHIJKLMNOPQRST", 10, 10, spacing), "ABCDEFG...")
        self.assertEqual(evopack._fit("SHORT", 100, 10, spacing), "SHORT")

    def test_load_package_rejects_bad_manifest_and_files(self):
        cases = [
            ("not a dict", []),
            ("bad format", dict(self.package, format=99)),
            ("missing app id", dict(self.package, apps=[dict(self.package["apps"][0], id="")])),
            ("id is no file name", dict(self.package, apps=[dict(self.package["apps"][0], id="too_long_id")])),
            ("bad hash", dict(self.package, apps=[dict(self.package["apps"][0], sha256="0" * 64)])),
            ("path escape", dict(self.package, apps=[dict(self.package["apps"][0], file="../outside")])),
            ("not an app", dict(self.package, apps=[dict(self.package["apps"][0],
                                                         **write_entry(self.root, "apps/raw.evapp", b"raw"))])),
            ("missing file", dict(self.package, apps=[dict(self.package["apps"][0], file="apps/none.bin")])),
        ]
        for label, package in cases:
            with self.subTest(label=label):
                (self.root / "package.json").write_text(json.dumps(package))
                with self.assertRaises(ValueError):
                    evopack.load_package(self.root)
        (self.root / "package.json").write_text(json.dumps(self.package))

        package = json.loads(json.dumps(self.package))
        del package["apps"][0]["sha256"]
        (self.root / "package.json").write_text(json.dumps(package))
        with self.assertRaises(ValueError):
            evopack.load_package(self.root)

    def test_build_install_payload(self):
        resident = evopack.compose_resident(self.root, self.package)
        built, modules, source = evopack.build_install_payload(self.root, self.package)
        self.assertEqual(built, resident)
        self.assertTrue(source.startswith(evopack.SETUP_MARK + "\n"))
        names = [name for name, _ in modules]
        self.assertEqual(len(names), math.ceil(len(resident) / evopack.CHUNK_SIZE))
        self.assertEqual(names[0], "evoa")
        for name, raw in modules:
            body, checksum = raw[:-2], int.from_bytes(raw[-2:], "big")
            self.assertEqual(mpypack._PackHelpers.evo_checksum(body), checksum)
            self.assertIn(b"M\x05\x03\x1f", raw)
            self.assertIn(f"import {name}".encode(), source.encode())
        alloc_match = re.search(r'_A64="([^"]+)"', source)
        self.assertIsNotNone(alloc_match)
        alloc = base64.b64decode(alloc_match.group(1))
        self.assertEqual(alloc, evopack.make_alloc_payload((self.root / "alloc_payload.bin").read_bytes(), len(resident)))

    def test_build_install_payload_os_versions(self):
        for os_version, expected_type, expected_marker in (
            ("7.0.0.3996", 15, b"\x64type\x0f"),
            ("7.1.0.4421", 18, b"\x64type\x12"),
        ):
            with self.subTest(os_version=os_version):
                built, modules, source = evopack.build_install_payload(
                    self.root, self.package, os_version=os_version)
                self.assertEqual(evopack.profiles.module_type_for_os(os_version), expected_type)
                if expected_type == 18:
                    self.assertEqual(len(built), len(evopack.compose_resident(self.root, self.package)))
                    self.assertEqual(modules, [])
                    self.assertIn(b"_R64=", source.encode())
                    match = re.search(r'_A64="([^"]+)"', source)
                    self.assertIsNotNone(match)
                    alloc = base64.b64decode(match.group(1))
                    self.assertEqual(alloc, evopack.make_alloc_payload(
                        (self.root / "alloc_payload.bin").read_bytes(), len(built)))
                else:
                    self.assertEqual(len(built), len(evopack.compose_resident(self.root, self.package)))
                    self.assertEqual(len(modules), math.ceil(len(built) / evopack.CHUNK_SIZE))
                    for _, raw in modules:
                        self.assertIn(expected_marker, raw[:80])
                        body, checksum = raw[:-2], int.from_bytes(raw[-2:], "big")
                        self.assertEqual(mpypack._PackHelpers.evo_checksum(body), checksum)
                    self.assertIn(b"import evoa", source.encode())
        with self.assertRaises(ValueError):
            evopack.build_install_payload(self.root, self.package, os_version="9.9.9.9")


def png(width, height, color, rows, depth=8, palette=b"", alpha=b""):
    """A PNG file. `rows` are filter type and bytes."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, depth, color, 0, 0, 0))
    if palette:
        out += chunk(b"PLTE", palette)
    if alpha:
        out += chunk(b"tRNS", alpha)
    return out + chunk(b"IDAT", zlib.compress(b"".join(bytes([mode]) + row for mode, row in rows))) + chunk(b"IEND", b"")


class IconTests(unittest.TestCase):
    def test_filters_and_formats(self):
        want = [(10, 20, 30, 255), (12, 24, 36, 255)] * 2
        first, second = bytes((10, 20, 30, 12, 24, 36)), bytes((10, 20, 30, 12, 24, 36))
        for rows in ([(1, bytes((10, 20, 30, 2, 4, 6))), (2, bytes(6))],
                     [(0, first), (3, bytes((5, 10, 15, 1, 2, 3)))],
                     [(4, bytes((10, 20, 30, 2, 4, 6))), (4, bytes(6))],
                     [(0, first), (0, second)]):
            with self.subTest(filters=[mode for mode, _ in rows]):
                self.assertEqual(icons.read_png(png(2, 2, 2, rows)), (2, 2, want))
        self.assertEqual(icons.read_png(png(3, 1, 3, [(0, b"\x18")], 2, bytes(range(9)), b"\xff\0"))[2],
                         [(0, 1, 2, 255), (3, 4, 5, 0), (6, 7, 8, 255)])
        self.assertEqual(icons.read_png(png(2, 1, 2, [(0, first)], alpha=struct.pack(">3H", 12, 24, 36)))[2],
                         [(10, 20, 30, 255), (12, 24, 36, 0)])
        for bad in (b"GIF89a", png(2, 2, 2, [(0, first)]), png(1, 1, 2, [(0, bytes(6))], 16)):
            with self.subTest(bad=bad[:8]), self.assertRaises(ValueError):
                icons.read_png(bad)

    def test_packed_icon(self):
        pixel = {0: bytes((255, 0, 0, 255)), 1: bytes((0, 255, 0, 0)), 2: bytes((255, 0, 255, 255))}
        with tempfile.TemporaryDirectory() as td:
            path = pathlib.Path(td) / "icon.png"
            path.write_bytes(png(16, 16, 6, [(0, b"".join(pixel[min(x, 2)] for x in range(16)))] * 16))
            words = struct.unpack("<256H", icons.load(path))
            self.assertEqual(words[:3], (0xF800, icons.TRANSPARENT, icons.TRANSPARENT ^ 1))
            path.write_bytes(png(8, 8, 2, [(0, bytes(24))] * 8))
            with self.assertRaisesRegex(ValueError, "16x16"):
                icons.load(path)
        words = struct.unpack("<256H", icons.load("80" + "00" * 7))
        self.assertEqual([i for i, w in enumerate(words) if w != icons.TRANSPARENT], [0, 1, 16, 17])
        self.assertEqual(len(icons.load()), icons.BYTES)

    def test_bundled_icons(self):
        for app in (*json.loads((REPO / "apps/apps.json").read_text()), {"name": "doom"}):
            with self.subTest(app=app["name"]):
                icons.load(REPO / "apps" / app["name"] / "icon.png")


class AppPackageTests(unittest.TestCase):
    def test_roundtrip_and_validation(self):
        image = make_image(relocs=(0,))
        blob = evopack.build_app_package(image, "MY APP", "An app", "0011223344556677")
        self.assertEqual(evopack.validate_app_package(blob), blob)
        self.assertEqual(blob[evopack.APP_HEADER_SIZE:], image)
        self.assertEqual(blob[12:18], b"MY APP")
        for bad in (blob[:-1], blob + b"\0", b"EVAQ" + blob[4:], blob[:50], b""):
            with self.subTest(size=len(bad)), self.assertRaises(ValueError):
                evopack.validate_app_package(bad)
        with self.assertRaisesRegex(ValueError, "build it again"):
            evopack.validate_app_package(blob[:4] + struct.pack("<I", 2) + blob[8:])
        for icon in ("00", "zz" * 8, "missing.png"):
            with self.subTest(icon=icon), self.assertRaises(ValueError):
                evopack.build_app_package(image, "MY APP", "", icon)
        with self.assertRaisesRegex(ValueError, "not an EVOKER app"):
            evopack.build_app_package(b"raw code", "MY APP", "")

    def test_pack_app_cli(self):
        with tempfile.TemporaryDirectory() as td:
            source, output = pathlib.Path(td) / "app.bin", pathlib.Path(td) / "app.evapp"
            source.write_bytes(make_image())
            argv = ["pack_app.py", str(source), str(output), "--title", "CLI"]
            with mock.patch.object(sys, "argv", argv), mock.patch("builtins.print"):
                self.assertEqual(pack_app.main(), 0)
                self.assertEqual(evopack.validate_app_package(output.read_bytes())[12:15], b"CLI")
                source.write_bytes(b"raw code")
                self.assertEqual(pack_app.main(), 1)


class MpyTests(unittest.TestCase):
    def test_mpy_data_matches_reference(self):
        for n, (expected_len, expected_hash) in MPY_REFERENCE.items():
            with self.subTest(length=n):
                data = bytes((i * 37 + n) % 256 for i in range(n))
                out = mpypack.build_mpy_data(data)
                self.assertEqual(len(out), expected_len)
                self.assertEqual(hashlib.sha256(out).hexdigest(), expected_hash)

    def test_type15_wrapper(self):
        raw = mpypack.build_module_bytes("evoa", b"hello")
        body, checksum = raw[:-2], int.from_bytes(raw[-2:], "big")
        self.assertEqual(mpypack._PackHelpers.evo_checksum(body), checksum)
        self.assertIn(b"\x64type\x0f", raw[:80])
        self.assertIn(b"hello", raw)
        self.assertIn(b"evoa", raw)

    def test_type18_wrapper(self):
        raw = mpypack.build_module_bytes("evoa", b"hello", module_type=18)
        body, checksum = raw[:-2], int.from_bytes(raw[-2:], "big")
        self.assertEqual(mpypack._PackHelpers.evo_checksum(body), checksum)
        self.assertIn(b"\x64type\x12", raw[:80])
        self.assertIn(b"\x65flags\x01", raw[:80])
        self.assertIn(b"hello", raw)
        self.assertIn(b"evoa", raw)
        with self.assertRaises(ValueError):
            mpypack.build_module_bytes("evoa", b"hello", module_type=99)


class AllocPayloadTests(unittest.TestCase):
    def test_patches_size_immediates(self):
        template = bytearray(0x120)
        template[0x84:0x8C] = ALLOC_TEMPLATE_SENTINEL
        template = bytes(template)
        self.assertEqual(evopack.make_alloc_payload(template, 0x7D54)[0x84:0x8C].hex(), "47f65451c0f20001")
        self.assertEqual(evopack.make_alloc_payload(template, 0x10FE4)[0x84:0x8C].hex(), "40f6e471c0f20101")
        with self.assertRaises(ValueError):
            evopack.make_alloc_payload(bytes(0x120), 0x100)
        with self.assertRaises(ValueError):
            evopack.make_alloc_payload(b"short", 0x100)


if __name__ == "__main__":
    unittest.main()
