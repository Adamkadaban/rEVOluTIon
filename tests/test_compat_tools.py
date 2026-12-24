import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

try:
    from PIL import Image
except ImportError:
    Image = None
try:
    import yaml  # noqa: F401
except ImportError:
    yaml = None

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))
import zx7  # noqa: E402


class Zx7Tests(unittest.TestCase):
    def test_roundtrip(self):
        cases = [b"x", b"AAAAAA", b"hello hello hello hello",
                 bytes(range(64)) * 7, (b"abcdefghij" * 400),
                 bytes((i * 37) & 255 for i in range(3000))]
        for data in cases:
            with self.subTest(size=len(data)):
                c = zx7.compress(data)
                self.assertEqual(zx7.decompress(c, len(data)), data)

    def test_rejects_bad_streams(self):
        with self.assertRaises(ValueError):
            zx7.decompress(b"")
        with self.assertRaises(ValueError):
            zx7.decompress(b"\x41")  # missing flag/data
        # A match before any output / offset past start must be rejected.
        with self.assertRaises(ValueError):
            zx7.decompress(bytes([0x41, 0x88, 0x00, 0x00]))


@unittest.skipIf(Image is None or yaml is None,
                 "Pillow and PyYAML are required for convimg tests")
class ConvimgTests(unittest.TestCase):
    def run_convimg(self, d, cfg):
        cfg_path = pathlib.Path(d) / "convimg.yaml"
        cfg_path.write_text(cfg)
        r = subprocess.run([sys.executable, str(REPO / "evoker/tools/convimg.py"),
                            str(cfg_path), "-o", str(pathlib.Path(d) / "out")],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        return pathlib.Path(d) / "out"

    def test_generated_palette_and_fixed_transparency(self):
        with tempfile.TemporaryDirectory() as d:
            Image.new("RGBA", (2, 2), (0, 255, 0, 255)).save(f"{d}/green.png")
            im = Image.new("RGBA", (2, 1))
            im.putdata([(255, 0, 0, 255), (0, 0, 0, 0)])
            im.save(f"{d}/mix.png")
            out = self.run_convimg(d, """\
palettes:
  - name: pal
    max-entries: 8
    fixed-entries:
      - color: {index: 0, r: 0, g: 0, b: 0}
    images: automatic
converts:
  - name: sprites
    palette: pal
    transparent-color-index: 0
    images: [green.png, mix.png]
outputs:
  - type: c
    include-file: gfx.h
    palettes: [pal]
    converts: [sprites]
""")
            gfx = (out / "gfx.h").read_text()
            self.assertIn('#include "pal.h"', gfx)
            self.assertIn('#include "green.h"', gfx)
            self.assertIn('#include "mix.h"', gfx)
            green = (out / "green.c").read_text()
            self.assertIn("green_data[6]", green)
            # fixed index 0 is black, green gets index 1, opacity preserved
            self.assertIn("0x02,0x02,0x01,0x01,0x01,0x01", green)
            mix = (out / "mix.c").read_text()
            # red opaque gets another index (2), transparent maps to index 0
            self.assertIn("0x02,0x01,0x02,0x00", mix)
            pal = (out / "pal.c").read_text()
            self.assertIn("pal[16]", pal)
            self.assertIn("0x00,0x00,0x00,0x00", pal)

    def test_xlibc_palette_default(self):
        with tempfile.TemporaryDirectory() as d:
            im = Image.new("RGBA", (2, 1))
            im.putdata([(0, 0, 0, 255), (0, 0, 0, 0)])
            im.save(f"{d}/spr.png")
            out = self.run_convimg(d, """\
converts:
  - name: sprites
    palette: xlibc
    transparent-color-index: 0
    images: [spr.png]
outputs:
  - type: c
    include-file: gfx.h
    converts: [sprites]
""")
            self.assertFalse((out / "xlibc.h").exists())
            data = (out / "spr.c").read_text()
            self.assertIn("spr_data[4]", data)
            self.assertIn("0x02,0x01,0x00,0x00", data)

    def test_direct_cli(self):
        with tempfile.TemporaryDirectory() as d:
            Image.new("RGBA", (1, 1), (10, 20, 30, 255)).save(f"{d}/one.png")
            r = subprocess.run([sys.executable, str(REPO / "evoker/tools/convimg.py"),
                                str(pathlib.Path(d) / "one.png"), "--output-dir", f"{d}/out",
                                "--palette-name", "my_pal"],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertTrue((pathlib.Path(d) / "out" / "one.h").is_file())
            self.assertTrue((pathlib.Path(d) / "out" / "my_pal.c").is_file())


if __name__ == "__main__":
    unittest.main()
