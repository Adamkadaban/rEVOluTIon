import shutil
import struct
import tempfile
import unittest
from pathlib import Path

from evoker.tools import evimg as e
from evoker.tools.build_app import build_app


class TestImage(unittest.TestCase):
    def test_validation(self):
        data = e.HEADER.pack(b"EV2I", 2, 32, 8, 2, 8, 2, 40, 0) + bytes(12) + struct.pack("<I", 4)
        self.assertEqual(e.validate_ev2i(data + b"x", 48)["entry_offset"], 2)
        for bad in (data[:-1], data+b"x", b""):
            with self.assertRaises(ValueError):
                e.validate_ev2i(bad)
        for pos, value in [(0,0),(4,1),(6,0),(8,7),(8,65540),(12,1),(12,8),
                           (16,4),(16,61448),(20,1),(24,39),(28,1),(44,0),(44,2),(44,8)]:
            bad = bytearray(data)
            struct.pack_into("<I", bad, pos, value)
            with self.assertRaises(ValueError):
                e.validate_ev2i(bad)

    @unittest.skipUnless(shutil.which("arm-none-eabi-gcc"), "needs ARM GCC")
    def test_relocations(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
            src = Path(tmp)/"test.c"
            src.write_text("""
volatile int global=3, zero;
extern int missing __attribute__((weak));
int *volatile weakptr=&missing;
const char *volatile strings[]={"one","two"};
static void __attribute__((constructor)) init(void){zero=global;}
void (*volatile funcs[])(void)={init};
int app_main(int i){ funcs[0](); return strings[i][0]+zero+global+(weakptr!=0); }
""")
            data = build_app(src, src.with_suffix(".bin"), "arm-none-eabi-gcc", True,
                             "arm-none-eabi-ld")
            h = e.validate_ev2i(data)
            self.assertEqual(h["bss_size"], 8)
            self.assertGreaterEqual(h["fixup_count"], 9)
            raw = bytearray(next(Path(tmp).glob("*/app.elf")).read_bytes())
            self.assertEqual(e.parse_elf_image(raw), data)
            raw_no_thumb = bytearray(raw)
            struct.pack_into("<I", raw_no_thumb, 24, 0)
            with self.assertRaisesRegex(ValueError, "Thumb"):
                e.parse_elf_image(raw_no_thumb)
            elf = e.Elf(raw, 2)
            rel = next(s for s in elf.sections if s[1]==9 and s[7]==elf.names.index(b".image"))
            kinds = raw[rel[4]+4:rel[4]+rel[5]:8]
            self.assertIn(38, kinds)
            self.assertEqual(kinds.count(2)+kinds.count(38)-1, h["fixup_count"])
            pos = rel[4]+8*kinds.index(38)
            for off in (1, h["image_size"]):
                bad = raw.copy()
                struct.pack_into("<I", bad, pos, off)
                with self.assertRaisesRegex(ValueError, "fixup"):
                    e.parse_elf_image(bad)
            raw[pos+4] = 47
            with self.assertRaisesRegex(ValueError, "unsupported ARM relocation"):
                e.parse_elf_image(raw)

    @unittest.skipUnless(shutil.which("arm-none-eabi-gcc") and shutil.which("arm-none-eabi-ld"),
                         "needs ARM GCC and ld")
    def test_rejects_pc_relative_relocation_to_absolute_symbol(self):
        import subprocess
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
            tmp = Path(tmp)
            (tmp / "a.s").write_text(
                ".syntax unified\n.thumb\n.section .image,\"ax\",%progbits\n"
                ".global _start\n.thumb_func\n_start:\n  .word abs_sym - .\n")
            (tmp / "a.ld").write_text(
                "SECTIONS { .image 0 : { KEEP(*(.image)) } "
                ".bss 0x10000 (NOLOAD) : { *(.bss*) } } abs_sym = 0x12345678;\n")
            subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m33+nodsp", "-mthumb",
                            "-c", str(tmp / "a.s"), "-o", str(tmp / "a.o")], check=True)
            subprocess.run(["arm-none-eabi-ld", "--emit-relocs", "-T", str(tmp / "a.ld"),
                            "--entry", "_start", "-o", str(tmp / "a.elf"),
                            str(tmp / "a.o")], check=True)
            with self.assertRaisesRegex(ValueError, "PC-relative"):
                e.parse_elf_image((tmp / "a.elf").read_bytes())
