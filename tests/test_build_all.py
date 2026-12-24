import argparse
import os
import pathlib
import stat
import struct
import sys
import tempfile
import unittest
from unittest import mock

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))

import build_all  # noqa: E402
import evopack  # noqa: E402


def make_ev2i(image=bytes(64)):
    return struct.pack("<4sHH6I", b"EV2I", 2, 32, len(image), 0, 0, 0,
                       32 + len(image), 0) + image


class SelectionTests(unittest.TestCase):
    def test_parse_selection_uses_manifest_order_and_deduplicates(self):
        args = argparse.Namespace(apps=["snake,pong", "snake"])
        chosen = build_all.parse_selection(args)
        self.assertEqual([a["name"] for a in chosen], ["pong", "snake"])

    def test_parse_selection_defaults_to_all_and_rejects_unknown(self):
        chosen = build_all.parse_selection(argparse.Namespace(apps=None))
        self.assertEqual(chosen, build_all.ALL_APPS)
        with self.assertRaises(SystemExit):
            build_all.parse_selection(argparse.Namespace(apps=["missing"]))


class OutputDirTests(unittest.TestCase):
    def test_rejects_repo_and_source_directories(self):
        for path in (build_all.ROOT, build_all.ROOT / "apps", build_all.EVOKER):
            with self.subTest(path=path):
                with self.assertRaises(SystemExit):
                    build_all.package_output_dir(path)

    def test_accepts_temp_directory(self):
        with tempfile.TemporaryDirectory() as td:
            self.assertEqual(build_all.package_output_dir(td), pathlib.Path(td).resolve())


class ResolveToolTests(unittest.TestCase):
    @unittest.skipIf(os.name == "nt", "POSIX execute bits only")
    def test_rejects_non_executable_file_and_accepts_executable(self):
        with tempfile.TemporaryDirectory() as td:
            plain = pathlib.Path(td) / "plain.txt"
            plain.write_text("data")
            self.assertIsNone(build_all.resolve_tool(str(plain)))
            tool = pathlib.Path(td) / "tool"
            tool.write_text("#!/bin/sh\n")
            tool.chmod(tool.stat().st_mode | stat.S_IXUSR)
            self.assertEqual(build_all.resolve_tool(str(tool)), os.path.abspath(str(tool)))


class ArchiveSelectionTests(unittest.TestCase):
    def test_picks_five_largest_in_manifest_order(self):
        sizes = {"a": 100, "b": 700, "c": 300, "d": 0x9000, "e": 500, "f": 600, "g": 200}
        self.assertEqual(build_all.select_archive_apps(sizes), ["b", "c", "d", "e", "f"])

    def test_keeps_one_app_resident(self):
        self.assertEqual(build_all.select_archive_apps({"a": 100}), [])
        self.assertEqual(build_all.select_archive_apps({"a": 100, "b": 200}), ["b"])

    def test_size_limit(self):
        limit = evopack.EV2I_MAX_SIZE
        self.assertEqual(build_all.select_archive_apps({"a": 100, "b": limit}), ["b"])
        self.assertEqual(build_all.select_archive_apps({"a": 100, "b": limit + 1}), ["a"])


class BuildAppTests(unittest.TestCase):
    def build(self, output):
        with tempfile.TemporaryDirectory() as td:
            out = pathlib.Path(td) / "demo.bin"
            out.write_bytes(make_ev2i(b"old!"))

            def fake_run(cmd, cwd=None):
                self.assertEqual(cmd[1], str(build_all.TOOLS / "build_app.py"))
                self.assertEqual(cmd[2:], [str((build_all.ROOT / "apps/demo/demo.c").resolve()),
                                           str(out.resolve()), "--cc", "my-cc"])
                if output is not None:
                    out.write_bytes(output)

            with mock.patch.object(build_all, "run", fake_run), \
                    mock.patch.object(build_all, "CC", "my-cc"):
                return build_all.build_app("apps/demo/demo.c", out)

    def test_returns_ev2i(self):
        self.assertEqual(self.build(make_ev2i()), make_ev2i())

    def test_rejects_raw_malformed_and_missing_output(self):
        for output in (b"raw code", make_ev2i()[:-1], None):
            with self.subTest(output=output):
                with self.assertRaises(SystemExit):
                    self.build(output)


class CoreLayoutTests(unittest.TestCase):
    def test_launcher_limit(self):
        with self.assertRaisesRegex(SystemExit, "launcher size"):
            build_all.build_core(0xD31)

    def test_rejects_stale_dynamic_offset(self):
        with tempfile.TemporaryDirectory() as td:
            source = pathlib.Path(td) / "dynamic.S"
            with mock.patch.object(build_all, "RUNTIME", pathlib.Path(td)):
                source.write_text(".equ DYNAMIC_OFF, 0x1E30\n")
                build_all.check_sdk_offsets()
                source.write_text(".equ DYNAMIC_OFF, 0x2000\n")
                with self.assertRaisesRegex(SystemExit, "DYNAMIC_OFF"):
                    build_all.check_sdk_offsets()


class WritePackageTests(unittest.TestCase):
    def test_manifest_describes_ev2i_apps(self):
        images = {"one": make_ev2i(bytes(64)), "two": make_ev2i(bytes(0x4000))}
        alloc = bytearray(0x120)
        alloc[0x84:0x8C] = bytes.fromhex("47f28021c0f20001")
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td) / "root"
            selected = []
            for name in images:
                src = root / "apps" / name / f"{name}.c"
                src.parent.mkdir(parents=True)
                src.write_text("")
                selected.append({"name": name, "title": name.upper(), "desc": ""})
            (root / "api").mkdir()
            spacing = (REPO / "api/font_ce_spacing.bin").read_bytes()
            (root / "api/font_ce_spacing.bin").write_bytes(spacing)
            out = pathlib.Path(td) / "package"
            with mock.patch.object(build_all, "ROOT", root), \
                    mock.patch.object(build_all, "build_app",
                                      lambda src, _out: images[pathlib.Path(src).stem]), \
                    mock.patch("builtins.print"):
                package = build_all.write_package(
                    out, selected, bytes(evopack.APPS_START), bytes(alloc), 0)
            self.assertEqual({a["id"]: a["size"] for a in package["apps"]},
                             {name: len(data) for name, data in images.items()})
            self.assertEqual(package["archive_apps"], ["two"])
            for name, data in images.items():
                self.assertEqual((out / f"apps/{name}.bin").read_bytes(), data)


if __name__ == "__main__":
    unittest.main()
