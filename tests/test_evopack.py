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

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))

import evopack  # noqa: E402
import mpypack  # noqa: E402

ALLOC_TEMPLATE_SENTINEL = bytes.fromhex("47f28021c0f20001")
MPY_REFERENCE = {
    0: (32, "dfc9bb46c1c74859be39f563c7f0270ceb35f225f3d9f6dc97cc196a76fe3984"),
    1: (33, "29c148ded8c64d6ef2126d3f1852536a6448f12e14f238d9688265bf4796b8ee"),
    127: (159, "9aa08c729327da96ceb2028962b68762b81656832edac09aacb0d0a10ae3f6bb"),
    128: (161, "fe1b714c24b8cc02e5205b95aebff239845e48c5341bd618173e50571bc73cfa"),
    200: (233, "8ab40ea1eef4f64d59e2f58f5b88d4fc5f8162d66bbe92fa9414cfb252f1a94d"),
    3184: (3217, "e1eff072f8d3a8fd8e548e7731a05ed2576365c7ce241e4486fbf5a69d9c2751"),
    16000: (16033, "5009d0fceb3455b616ad53efcc7ae4e77542f8167640bc52317f98b506584f64"),
}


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
        data = bytes((i * 31 + j * 5) & 0xFF for j in range(40 + i * 17))
        entry = {"id": app["id"], "title": app["title"], "desc": app["desc"],
                 "icon": app.get("icon", "00ff81818181ff00")}
        entry.update(write_entry(root, f"apps/{app['id']}.bin", data))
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

    def test_archive_apps_partition_and_validation(self):
        package = dict(self.package)
        package["archive_apps"] = ["gamma"]
        (self.root / "package.json").write_text(json.dumps(package))
        loaded = evopack.load_package(self.root)
        self.assertEqual(evopack.partition_apps(loaded, ["alpha", "beta", "gamma"]),
                         (["alpha", "beta"], ["gamma"]))
        self.assertEqual(evopack.partition_apps(loaded, ["gamma"]), (["gamma"], []))
        resident, _, _ = evopack.build_install_payload(self.root, loaded, ["alpha", "beta", "gamma"])
        gamma_blob = (self.root / "apps/gamma.bin").read_bytes()
        self.assertNotIn(gamma_blob, resident)
        for bad in (["nope"], ["gamma", "gamma"], "gamma"):
            bad_package = dict(package)
            bad_package["archive_apps"] = bad
            (self.root / "package.json").write_text(json.dumps(bad_package))
            with self.assertRaises(ValueError):
                evopack.load_package(self.root)

    def test_subset_composition_and_order(self):
        for selected in (["alpha"], ["gamma", "alpha"], ["alpha", "beta", "gamma"]):
            with self.subTest(selected=selected):
                resident = evopack.compose_resident(self.root, self.package, selected)
                fields = struct.unpack_from("<II10I", resident, evopack.HEADER_OFF)
                magic, version, count = fields[:3]
                icon_n, icon_s, meta, desc, rows, save, font, total, apps_start = fields[3:]
                self.assertEqual((magic, version), (evopack.HEADER_MAGIC, 1))
                self.assertEqual(count, len(selected))
                self.assertEqual(total, len(resident))
                self.assertEqual(apps_start, evopack.APPS_START)
                order = [app_id for app_id in ("alpha", "beta", "gamma") if app_id in selected]
                self.assertLess(apps_start, min(icon_n, icon_s, meta, desc, rows, save, font))
                self.assertEqual(len(resident) % 4, 0)
                dyn_start = len(resident) - evopack.DYN_CODE_MAX
                self.assertEqual(resident[dyn_start:], b"\0" * evopack.DYN_CODE_MAX)

                offsets = struct.unpack_from(
                    f"<{count}I", resident, evopack.HEADER_OFF + evopack.HDR_APP_OFFSETS
                )
                for i, app_id in enumerate(order):
                    entry = next(a for a in self.package["apps"] if a["id"] == app_id)
                    blob = (self.root / entry["file"]).read_bytes()
                    self.assertEqual(resident[offsets[i]:offsets[i] + len(blob)], blob)
                    catalog = resident[evopack.CATALOG_OFF + i * evopack.CATALOG_ENTRY_SIZE:][:56]
                    self.assertEqual(catalog.split(b"\0", 1)[0].decode(), entry["title"])

                for entry in self.package["apps"]:
                    if entry["id"] in selected:
                        continue
                    blob = (self.root / entry["file"]).read_bytes()
                    self.assertNotIn(blob, resident)

                for i in range(count, evopack.MAX_APPS):
                    offset = evopack.HEADER_OFF + evopack.HDR_APP_OFFSETS + i * 4
                    self.assertEqual(struct.unpack_from("<I", resident, offset)[0], 0)

                self.assertEqual(
                    resident[icon_n:icon_n + 314],
                    (self.root / "assets/icon_n.bin").read_bytes(),
                )
                self.assertEqual(
                    resident[icon_s:icon_s + 312],
                    (self.root / "assets/icon_s.bin").read_bytes(),
                )
                spacing = (self.root / "assets/font_spacing.bin").read_bytes()
                self.assertEqual(resident[font:font + len(spacing)], spacing)
                for start, size in ((meta, evopack.META_SIZE), (desc, evopack.DESC_SIZE),
                                    (rows, evopack.ROWS_SIZE), (save, evopack.SAVE_SIZE)):
                    self.assertEqual(resident[start:start + size], b"\0" * size)

    def test_catalog_truncates_long_text(self):
        package = dict(self.package)
        package["apps"] = [dict(self.package["apps"][0])]
        package["apps"][0].update(
            title="A" * 30, desc="Very long description that should be shortened",
            icon="00112233445566778899aabbccddeeff",
        )
        resident = evopack.compose_resident(self.root, package, ["alpha"])
        entry = resident[evopack.CATALOG_OFF:evopack.CATALOG_OFF + evopack.CATALOG_ENTRY_SIZE]
        name = entry[:16].split(b"\0", 1)[0].decode()
        desc = entry[16:56].split(b"\0", 1)[0].decode()
        self.assertLessEqual(len(name), 15)
        self.assertTrue(desc.endswith("..."))
        self.assertEqual(entry[56], 1)
        self.assertEqual(len(entry[57:65]), 8)

    def test_catalog_handles_bad_icon_and_narrow_text(self):
        package = dict(self.package)
        package["apps"] = [dict(self.package["apps"][0])]
        package["apps"][0].update(icon=None)
        resident = evopack.compose_resident(self.root, package, ["alpha"])
        entry = resident[evopack.CATALOG_OFF:evopack.CATALOG_OFF + evopack.CATALOG_ENTRY_SIZE]
        self.assertEqual(entry[57:65], bytes.fromhex("00ff81818181ff00"))
        spacing = bytes([1] * 95)
        self.assertEqual(evopack._fit("ABCDEFGHIJKLMNOPQRST", 10, 10, spacing), "ABCDEFG...")
        self.assertEqual(evopack._fit("SHORT", 100, 10, spacing), "SHORT")

    def test_rejects_unknown_and_empty_selection(self):
        with self.assertRaises(ValueError):
            evopack.compose_resident(self.root, self.package, [])
        with self.assertRaises(ValueError):
            evopack.compose_resident(self.root, self.package, ["missing"])

    def test_rejects_bad_hash(self):
        package = json.loads(json.dumps(self.package))
        package["apps"][0]["sha256"] = "0" * 64
        with self.assertRaises(ValueError):
            evopack.compose_resident(self.root, package, ["alpha"])

    def test_rejects_path_escape(self):
        package = json.loads(json.dumps(self.package))
        package["apps"][0]["file"] = "../outside.bin"
        with self.assertRaises(ValueError):
            evopack.compose_resident(self.root, package, ["alpha"])

    def test_load_package_rejects_bad_manifest_and_files(self):
        cases = [
            ("not a dict", []),
            ("bad format", dict(self.package, format=99)),
            ("missing app id", dict(self.package, apps=[dict(self.package["apps"][0], id="")])),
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
        selected = ["gamma", "alpha"]
        resident = evopack.compose_resident(self.root, self.package, selected)
        built, modules, source = evopack.build_install_payload(self.root, self.package, selected)
        self.assertEqual(built, resident)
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
            ("7.1.0.4404", 18, b"\x64type\x12"),
        ):
            with self.subTest(os_version=os_version):
                built, modules, source = evopack.build_install_payload(
                    self.root, self.package, ["alpha"], os_version=os_version)
                self.assertEqual(len(built), len(evopack.compose_resident(self.root, self.package, ["alpha"])))
                self.assertEqual(len(modules), math.ceil(len(built) / evopack.CHUNK_SIZE))
                for _, raw in modules:
                    self.assertIn(expected_marker, raw[:80])
                    body, checksum = raw[:-2], int.from_bytes(raw[-2:], "big")
                    self.assertEqual(mpypack._PackHelpers.evo_checksum(body), checksum)
                self.assertIn(b"import evoa", source.encode())
                self.assertEqual(evopack.profiles.module_type_for_os(os_version), expected_type)
        with self.assertRaises(ValueError):
            evopack.build_install_payload(self.root, self.package, ["alpha"], os_version="9.9.9.9")


class AppPackageTests(unittest.TestCase):
    def test_app_package_roundtrip_and_validation(self):
        code = bytes(range(64))
        blob = evopack.build_app_package(code, "MY APP", "A standalone app",
                                         "0011223344556677")
        self.assertTrue(blob.startswith(b"EVAP"))
        self.assertEqual(evopack.validate_app_package(blob), blob)
        version, code_len = struct.unpack_from("<II", blob, 4)
        self.assertEqual((version, code_len), (evopack.APP_VERSION, len(code)))
        self.assertEqual(blob[evopack.APP_HEADER_SIZE:], code)
        self.assertEqual(blob[12:28].split(b"\0", 1)[0], b"MY APP")
        with self.assertRaises(ValueError):
            evopack.build_app_package(b"", "X", "")
        with self.assertRaises(ValueError):
            evopack.build_app_package(b"x" * (evopack.DYN_CODE_MAX + 1), "X", "")
        with self.assertRaises(ValueError):
            evopack.build_app_package(b"x", "X", "", "not-an-icon")
        with self.assertRaises(ValueError):
            evopack.build_app_package(b"x", "X", "", "00112233445566")
        with self.assertRaises(ValueError):
            evopack.validate_app_package(blob[:-1])
        with self.assertRaises(ValueError):
            evopack.validate_app_package(b"NOPE" + blob[4:])
        with self.assertRaises(ValueError):
            evopack.validate_app_package(blob[:10])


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
