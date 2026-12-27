import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))
import build_app  # noqa: E402
import evimg  # noqa: E402

SOURCE = """
#include <evo_api.h>
int counter = 7;
const char *names[] = {"one", "two"};
int *slots[] = {&counter};
char big[100000];
int main(void) { big[counter] = names[counter & 1][0]; return *slots[0] + big[7]; }
"""


def build_project(source, folder):
    project = pathlib.Path(folder)
    (project / "src").mkdir()
    (project / "src/main.c").write_text(source)
    env = {**os.environ, "NAME": "big", "TITLE": "Big", "HEAP_MIN": "0x1000"}
    subprocess.run([sys.executable, str(REPO / "api/project.py"), "image"], cwd=project, env=env,
                   check=True, capture_output=True, text=True)
    return (project / "bin/big.bin").read_bytes()


class ImageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory(dir=REPO / "tests") as td:
            cls.image = build_project(SOURCE, td)

    def test_pointers_are_relocated_in_ram_only(self):
        h = evimg.validate(self.image)
        self.assertGreater(h["bss_size"], 100000)
        self.assertEqual(h["heap_min"], 0x1000)
        ram = 64 + h["text_size"]
        table = struct.unpack_from(f"<{h['reloc_count']}I", self.image, ram + h["data_size"])
        values = [struct.unpack_from("<I", self.image, ram + off)[0] for off in table]
        self.assertTrue(any(evimg.TEXT_LINK <= v < evimg.RAM_LINK for v in values))
        self.assertTrue(any(v >= evimg.RAM_LINK for v in values))

    def test_rejects_damage(self):
        h = evimg.validate(self.image)
        last = len(self.image) - 4
        for off, value in ((8, h["text_size"] + 4), (28, h["text_size"]),
                           (last, h["data_size"]), (24, 0x200000)):
            bad = bytearray(self.image)
            struct.pack_into("<I", bad, off, value)
            with self.subTest(off=off), self.assertRaises(ValueError):
                evimg.validate(bytes(bad))
        with self.assertRaises(ValueError):
            evimg.validate(self.image[:-4])


class RelocationTests(unittest.TestCase):
    def build(self, source, flags):
        with tempfile.TemporaryDirectory(dir=REPO / "tests") as td:
            td = pathlib.Path(td)
            (td / "app.c").write_text(source)
            cc = build_app.find_cc()
            subprocess.run([cc, *flags, "-c", str(td / "app.c"), "-o", str(td / "app.o")], check=True)
            return build_app.link_app(cc, build_app.find_ld(), [td / "app.o"], td / "app.elf", "app_main")

    def test_rejects_code_that_is_not_position_independent(self):
        source = "int value = 3; int app_main(void) { return value; }"
        self.assertTrue(evimg.is_image(self.build(source, build_app.FLAGS)))
        absolute = [f for f in build_app.FLAGS if "pic" not in f.lower()]
        for extra in ([], ["-fPIC"]):
            with self.subTest(extra=extra), self.assertRaisesRegex(ValueError, "build_app.py|unsupported"):
                self.build(source, [*absolute, *extra])


if __name__ == "__main__":
    unittest.main()
