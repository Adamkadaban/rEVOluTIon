"""The Game Boy app: its ROM converter, installer options and emulation core."""
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path[:0] = [str(REPO / "apps/gameboy"), str(REPO / "tests")]

import mkrom  # noqa: E402
import test_installer  # noqa: E402
from test_installer import install  # noqa: E402

BANK = mkrom.BANK


def rom(code=b"\x18\xfe", banks=2, cartridge=0, ram=0, title=b"TEST"):
    """A ROM that runs code at 0150. The banks after the first are numbered."""
    data = bytearray(b"".join(bytes([n]) * BANK for n in range(banks)))
    data[0x100:0x104] = b"\x00\xc3\x50\x01"
    data[0x104:0x104 + len(mkrom.LOGO)] = mkrom.LOGO
    data[0x134:0x150] = title.ljust(0x1C, b"\0")
    data[0x147:0x14A] = bytes([cartridge, 0, ram])
    data[0x150:0x150 + len(code)] = code
    return bytes(data)


class ConverterTests(unittest.TestCase):
    def test_banks_are_split_and_shared(self):
        numbered = rom(banks=100, cartridge=0x19)
        data = numbered + numbered[BANK:3 * BANK]
        files = mkrom.convert(data)
        name = mkrom.game_id(data)
        self.assertEqual(list(files), [name + "A", name + "B", name + "C"])
        crc, banks, stored, multicart = struct.unpack_from("<4xI8xHHB", files[name + "A"])
        self.assertEqual((banks, stored, multicart), (102, 100, 0))
        header = (mkrom.HEADER.size + 2 * banks + 3) & ~3
        index = struct.unpack_from(f"<{banks}H", files[name + "A"], mkrom.HEADER.size)
        parts = [files[name + "A"][header:], files[name + "B"][16:], files[name + "C"][16:]]
        pool = b"".join(parts)
        self.assertEqual(b"".join(pool[i * BANK:(i + 1) * BANK] for i in index), data)
        for part in files.values():
            self.assertLess(len(part), 0xFFFFF)
            self.assertEqual(part[4:8], struct.pack("<I", crc))
            # Anything else here makes the calculator reset when it lists its files.
            self.assertEqual(part[8:16], bytes(8))

    def test_bad_files_are_refused(self):
        for data in (b"", b"\0" * 0x8000, rom(cartridge=0x22)):
            with self.assertRaises(mkrom.RomError):
                mkrom.convert(data)


class InstallTests(unittest.TestCase):
    run_with = test_installer.InstallerTests.run_with

    def test_install_and_remove_keep_other_games(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "game.gb"
            path.write_bytes(rom(banks=50, cartridge=0x19))
            start = mkrom.game_id(path.read_bytes()).lower()
            calculator = test_installer.FakeCalculator({"gbzzzza": b"EGB1", start + "s": b"EGBS"})
            with self.assertRaisesRegex(install.InstallError, "EVOKER is not installed"):
                self.run_with(calculator, install.install_game, str(path), None)
            calculator.files["evosetup"] = install.evopack.SETUP_MARK.encode()
            self.run_with(calculator, install.install_game, str(path), None)
            self.assertEqual(calculator.log.pop(0), "+gameboy")
            # The list shows a game once its first part is there, so that goes last.
            self.assertEqual(calculator.log, [f"+{start}b", f"+{start}a"])
            self.assertIn(start + "s", calculator.files)
            self.run_with(calculator, install.remove_game, str(path))
            self.assertEqual(set(calculator.files), {"gbzzzza", "evosetup", "gameboy"})


@unittest.skipUnless(shutil.which("cc"), "needs a C compiler")
class CoreTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.host = pathlib.Path(cls.tmp.name) / "host"
        app = REPO / "apps/gameboy"
        subprocess.run(["cc", "-O1", "-I", app / "src", app / "test/host.c", app / "src/gb.c",
                        "-o", cls.host], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_rom(self, data, *options):
        """Registers B, C, D, E, H and L, and the save RAM."""
        path = pathlib.Path(self.tmp.name)
        (path / "rom.gb").write_bytes(data)
        out = subprocess.run([self.host, path / "rom.gb", "5", "-w", path / "ram", *options],
                             check=True, capture_output=True, text=True).stdout
        return bytes.fromhex(out.split("regs ")[1].split()[0]), (path / "ram").read_bytes()

    def test_saved_games(self):
        app, test = REPO / "apps/gameboy", self.host.with_name("store")
        subprocess.run(["cc", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize=alignment",
                        "-I", app / "src", "-I", REPO / "api", app / "test/store.c",
                        app / "src/store.c", app / "src/gb.c", "-o", test], check=True)
        run = subprocess.run([test], capture_output=True, text=True, env={"ASAN_OPTIONS": "detect_leaks=0"})
        self.assertEqual((run.stdout, run.returncode), ("ok\n", 0), run.stderr)

    def test_interrupt_wakes_halt(self):
        # Timer interrupts count in B until there are three.
        code = bytes.fromhex("af e00f 3e05 e007 3e04 e0ff 0600 fb 76 00 78 fe03 20f9 f3 18fe")
        data = bytearray(rom(code))
        data[0x50:0x52] = b"\x04\xd9"           # INC B; RETI
        self.assertEqual(self.run_rom(bytes(data))[0][0], 3)

    def test_multicart_moves_rom_and_ram(self):
        # As the 2-in-1 cartridge does it: open the mapper, set the size, the save RAM and
        # the start of the game, lock it, and jump. This runs from RAM.
        writes = [(0x0000, 0xC0)]
        for register, value in ((0xA1, 0), (0xA2, 0x34), (0xA3, 2), (0xA0, 0x80)):
            writes += [(0xA000, register), (0xA100, value)]
        # Then in the game: is the mapper locked, and which bank and RAM are there?
        writes += [(0x0000, 0xC0), (0xA000, 0xA3), (0xA100, 0), (0x0000, 0x0A), (0xA000, 0x77)]
        stub = b"".join(b"\x3e" + bytes([v]) + b"\xea" + struct.pack("<H", a) for a, v in writes)
        stub += b"\xfa\x00\x20\x47\xfa\x00\x50\x4f\x18\xfe"     # B = (2000), C = (5000)
        copy = b"\x21\x70\x01\x11\x00\xc0\x06" + bytes([len(stub)]) + \
            b"\x2a\x12\x13\x05\x20\xfa\xc3\x00\xc0"
        code = copy.ljust(0x20, b"\0") + stub
        registers, ram = self.run_rom(rom(code, banks=8, cartridge=0x13, ram=3), "-m")
        self.assertEqual(registers[:2], bytes([4, 5]))
        self.assertEqual((len(ram), ram[0], ram[0x8000]), (0x10000, 0, 0x77))


if __name__ == "__main__":
    unittest.main()
