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
import evimg  # noqa: E402
import evopack  # noqa: E402


def make_image(text=bytes(range(64)), data=bytes(8), bss=16, relocs=(), flags=0):
    """A minimal app image. `relocs` are offsets of RAM words that hold addresses."""
    ram = bytearray(data)
    for off in relocs:
        struct.pack_into("<I", ram, off, evimg.TEXT_LINK)
    header = evimg.HEADER.pack(evimg.MAGIC, evimg.VERSION, evimg.HEADER_SIZE, len(text), len(ram),
                               bss, 0, 0x1000, 0, 0, len(relocs), flags)
    return header + text + bytes(ram) + struct.pack(f"<{len(relocs)}I", *relocs)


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


class BuildAppTests(unittest.TestCase):
    def build(self, output):
        app = {"name": "demo", "title": "DEMO", "desc": ""}
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            (root / "apps/demo").mkdir(parents=True)
            (root / "apps/demo/demo.c").write_text("")
            stale = root / "demo.bin"
            stale.write_bytes(make_image())

            def fake_run(cmd, cwd=None):
                self.assertFalse(stale.exists())
                if output is not None:
                    pathlib.Path(cmd[3]).write_bytes(output)

            with mock.patch.object(build_all, "run", fake_run), \
                    mock.patch.object(build_all, "ROOT", root), \
                    mock.patch.object(build_all, "BUILD", root), \
                    mock.patch.object(build_all, "CC", "my-cc"):
                return build_all.build_app(app)

    def test_returns_package(self):
        self.assertEqual(self.build(make_image())[evopack.APP_HEADER_SIZE:], make_image())

    def test_rejects_malformed_and_missing_output(self):
        for output in (b"raw code", make_image()[:-1], None):
            with self.subTest(output=output), self.assertRaises(SystemExit):
                self.build(output)


class CoreLayoutTests(unittest.TestCase):
    def test_launcher_limit(self):
        with self.assertRaisesRegex(SystemExit, "launcher size"):
            build_all.build_core(evopack.LAUNCHER_MAX + 1)


class WritePackageTests(unittest.TestCase):
    def test_manifest_describes_apps(self):
        alloc = bytearray(0x120)
        alloc[0x84:0x8C] = struct.pack("<HHHH", *evopack._encode_movw(1, evopack.APPS_START),
                                       *evopack._encode_movt(1, 0))
        apps = {name: evopack.build_app_package(make_image(bytes(size)), name, "")
                for name, size in (("one", 64), ("two", 0x4000))}
        selected = [{"name": name, "title": name, "desc": ""} for name in apps]
        with tempfile.TemporaryDirectory() as td:
            out = pathlib.Path(td) / "package"
            (out / "apps").mkdir(parents=True)
            (out / "apps/gone.evapp").write_bytes(b"old")
            with mock.patch.object(build_all, "build_app", lambda app: apps[app["name"]]), \
                    mock.patch("builtins.print"):
                package = build_all.write_package(
                    out, selected, bytes(evopack.APPS_START), bytes(alloc), 0, apps["one"])
            self.assertEqual({a["id"]: a["size"] for a in package["apps"]},
                             {name: len(data) for name, data in apps.items()})
            self.assertEqual(sorted(p.name for p in (out / "apps").iterdir()),
                             ["doom.evapp", "one.evapp", "two.evapp"])


if __name__ == "__main__":
    unittest.main()
