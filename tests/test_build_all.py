import argparse
import os
import pathlib
import stat
import sys
import tempfile
import unittest

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))

import build_all  # noqa: E402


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


if __name__ == "__main__":
    unittest.main()
