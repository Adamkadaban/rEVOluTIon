"""The Game Boy app: its ROM converter, installer options and emulation core."""
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zlib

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
def save_file(number, memory, version=1):
    """A battery save as src/store.c writes it, behind EVOKER's header."""
    packed = b"".join(bytes([n - 1]) + memory[i:i + n] for i in range(0, len(memory), 128)
                      if (n := len(memory[i:i + 128])))
    return b"EVF1" + bytes(12) + struct.pack("<4sI8xII5sBH", b"EGBS", number, len(memory),
                                              zlib.crc32(memory), bytes(5), version, 0) + packed


def cbor(kind, data):
    size = len(data)
    head = bytes([kind + size]) if size < 24 else bytes([kind + 26]) + struct.pack(">I", size)
    return head + data


class BackupTests(unittest.TestCase):
    """--backup and --restore, with containers like the USB client makes them."""

    def setUp(self):
        self.calculator = test_installer.FakeCalculator()
        self.client = self.calculator.client()
        self.client.cbor_bytes = lambda data: cbor(0x40, data)
        self.client.evo_checksum = lambda body: sum(body) & 0xFFFF
        self.client._get_request = lambda url: install._binary_container(
            self.calculator.files[self.calculator.name(url)], b"")
        self.client._cbor_decode = self.decode
        self.folder = tempfile.TemporaryDirectory()
        self.path = pathlib.Path(self.folder.name) / "backup"
        self.addCleanup(self.folder.cleanup)
        self.asked = []

    def decode(self, raw):
        at = raw.index(b"data", raw.index(b"size")) + 4
        width = {0x58: 1, 0x59: 2, 0x5A: 4}.get(raw[at], 0)
        size = int.from_bytes(raw[at + 1:at + 1 + width], "big") if width else raw[at] - 0x40
        at += 1 + width
        return {"data": raw[at:at + size]}, at + size + 1

    def send(self, url, payload, timeout=0):
        self.calculator.files[self.calculator.name(url)] = self.decode(payload)[0]["data"]

    def run_with(self, function):
        with mock.patch.object(install, "evo_usb", self.client), \
                mock.patch.object(install, "_send", self.send), mock.patch("builtins.print"), \
                mock.patch.object(install.Progress, "ask", lambda ui, *text: self.asked.append(text[0])):
            function(str(self.path), install.Progress(False))

    def test_backup_and_restore(self):
        blue, red = bytes([1, 2]) * 16384, bytes(range(256)) * 128
        rom = mkrom.HEADER.pack(b"EGB1", 0, 128, 60, 1, b"GBAAAA", b"TWO")
        solo = mkrom.HEADER.pack(b"EGB1", 0, 2, 2, 0, b"GBBBBB", b"SOLO: 1/2")
        saves = {"gbaaaat": save_file(8, blue + red), "gbaaaay": b"EGBZ", "gbbbbbs": save_file(1, red),
                 "snakesv": b"EVF1" + bytes(12) + b"NAKE", "evokercf": b"EVKC", "visits": b"Visit 1"}
        others = {"gbaaaaa": rom, "gbbbbba": solo, "gbaaaab": b"EGB2" + bytes(0x10001), "evosetup": b"\x13\1" + install.evopack.SETUP_MARK.encode(), "evoa": b"abc",
                  "snake": b"EVAP", "hello": b"\x13\1\0\0", "dooma": b"EWD1"}
        # The older of two saves is copied, but does not become the .sav file.
        saves["gbaaaas"] = save_file(7, bytes(65536))
        self.calculator.files = {**saves, **others}
        self.run_with(install.backup)
        names = {path.name for path in self.path.iterdir()}
        self.assertEqual(names, {name.upper() + ".8xpy2" for name in saves} |
                         {"Pokemon Blue.sav", "Pokemon Red.sav", "SOLO_ 1_2.sav"})
        self.assertEqual((self.path / "Pokemon Blue.sav").read_bytes(), blue)
        self.assertEqual((self.path / "Pokemon Red.sav").read_bytes(), red)
        with self.assertRaisesRegex(install.InstallError, "exists already"):
            self.run_with(install.backup)

        # Nothing newer of these games may stay. Other games and files do.
        (self.path / "GBAAAAS.8xpy2").unlink()
        del saves["gbaaaas"]
        kept = {"gbaaaaz": b"EGBZ made later", "gbccccs": b"EGBS"}
        extra = {**kept, "gbaaaas": save_file(99, blue + blue)}
        self.calculator.files = {**others, **extra, "gbaaaat": b"EGBS other"}
        self.run_with(install.restore)
        self.assertEqual(self.calculator.files, {**others, **saves, **kept})
        self.assertEqual(self.asked, ["Files that will be replaced: GBAAAAT. "
                                      "Newer saves that will be deleted: GBAAAAS."])

    def test_a_state_alone_leaves_the_battery_saves(self):
        self.calculator.files = {"gbaaaaz": b"EGBZ"}
        self.run_with(install.backup)
        self.calculator.files = {"gbaaaas": b"EGBS"}
        self.run_with(install.restore)
        self.assertEqual(self.calculator.files, {"gbaaaaz": b"EGBZ", "gbaaaas": b"EGBS"})

    def test_failed_backup_leaves_no_folder(self):
        self.calculator.files = {"snakesv": b"NAKE", "blocksv": b"BLCK", "odd_name": b"x"}
        write = pathlib.Path.write_bytes
        with mock.patch.object(pathlib.Path, "write_bytes", autospec=True, side_effect=[4, OSError("full")]):
            with self.assertRaisesRegex(install.InstallError, "full"):
                self.run_with(install.backup)
        self.assertIs(pathlib.Path.write_bytes, write)
        self.assertEqual(list(self.path.parent.iterdir()), [])
        self.run_with(install.backup)           # the odd name is skipped
        self.assertEqual(len(list(self.path.iterdir())), 2)

    def test_interrupted_restore_says_to_run_it_again(self):
        self.calculator.files = {"snakesv": b"NAKE"}
        self.run_with(install.backup)
        for error in (RuntimeError("cable"), KeyboardInterrupt()):
            self.calculator.files = {"snakesv": b"NAKE other"}
            with mock.patch.object(self, "send", side_effect=error):
                with self.assertRaisesRegex(install.InstallError, "Run the same --restore again"):
                    self.run_with(install.restore)
        self.calculator.files = {"evosetup": b"version 1.2"}
        with self.assertRaisesRegex(install.InstallError, "newer EVOKER"):
            self.run_with(install.restore)

    def test_bad_backups_change_nothing(self):
        self.path.mkdir()
        before = dict(self.calculator.files)
        with mock.patch.object(install, "evo_usb", self.client):
            good = install._binary_container(b"NAKE1234", b"")
            app = install._binary_container(b"EVAP", b"")
        for files, message in (({}, "no backup"), ({"SNAKESV": good[:-3] + b"\0\0\0"}, "damaged"),
                               ({"SNAKESV": good, "SNAKE": app}, "not a save"),
                               ({"SNAKESV": good, "EVOSETUP": good}, "not a save"),
                               ({"SNAKESV": good, "1ABC": good}, "not a save")):
            for path in self.path.iterdir():
                path.unlink()
            for name, data in files.items():
                (self.path / (name + ".8xpy2")).write_bytes(data)
            with self.assertRaisesRegex(install.InstallError, message):
                self.run_with(install.restore)
            self.assertEqual(self.calculator.files, before)
        self.calculator.files = {"snake": b"EVAP"}
        self.path = self.path / "new"
        with self.assertRaisesRegex(install.InstallError, "no saves"):
            self.run_with(install.backup)
        self.assertFalse(self.path.exists())

    def test_unused_memory_has_no_sav_file(self):
        rom = mkrom.HEADER.pack(b"EGB1", 0, 128, 60, 1, b"GBAAAA", b"TWO")
        drawn = b"\1" * 0x2000 + bytes(0x6000)
        self.assertEqual(mkrom.sav_files(rom, drawn * 2), {})
        self.assertEqual(list(mkrom.sav_files(rom, drawn + bytes(0x7FFF) + b"\1")), ["Pokemon Red"])
        self.assertEqual(mkrom.sav_files(b"", bytes(0x2000)), {})

    def test_damaged_saves_have_no_sav_file(self):
        good = save_file(3, bytes(range(256)) * 32)[16:]
        self.assertEqual(mkrom.read_save(good), (3, bytes(range(256)) * 32))
        self.assertEqual(mkrom.read_save(good[:32] + b"\x7f" + good[33:-1]), None)
        self.assertEqual(mkrom.read_save(good[:40] + b"\xff" + good[41:]), None)
        self.assertEqual(mkrom.read_save(b""), None)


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
