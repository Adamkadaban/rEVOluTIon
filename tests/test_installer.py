import hashlib
import io
import pathlib
import struct
import sys
import tarfile
import tempfile
import types
import unittest
from unittest import mock

REPO = pathlib.Path(__file__).resolve().parents[1]
for folder in ("evoker/tools", "installer", "apps/doom"):
    sys.path.insert(0, str(REPO / folder))

import evopack  # noqa: E402
import install  # noqa: E402
import mkwad  # noqa: E402

class FakeCalculator:
    """The parts of the USB client that storing files needs. Files have contents."""

    def __init__(self, files=None, free=3_000_000, errors=(), reject=None):
        self.files, self.free, self.errors, self.reject = dict(files or {}), free, list(errors), reject
        self.log = []

    def client(self):
        return types.SimpleNamespace(
            cbor_text=lambda s: s.encode(), cbor_uint=lambda n: bytes([n & 255]),
            cbor_bytes=lambda data: b"<DATA>" + data, evo_checksum=lambda body: 0,
            url_encode_name_bytes=lambda tokens: tokens.hex(),
            build_appvar=lambda name, source: b"\x13\x01" + name.encode() + source.encode(),
            is_raw_transfer_error=lambda text, codes: any(f": {c} (" in text for c in codes),
            get_dynamic_info=lambda: {"archive": self.free},
            list_files=lambda: [{"name": n.upper(), "type": 15, "size": len(d)}
                                for n, d in self.files.items()],
            _cbor_decode=lambda raw: ({"data": raw}, len(raw)),
            _get_request=lambda url: self.files[self.name(url)], _put_request=self.put)

    def name(self, url):
        tokens = bytes.fromhex(url.split("name=")[1].split("&")[0])
        words = [int.from_bytes(tokens[i:i + 2], "little") for i in range(0, len(tokens), 2)]
        return "".join(chr(w - 0xE800 + 97) if w >= 0xE800 else chr(w - 0xE401 + 48) for w in words if w)

    def put(self, url, payload, timeout=0):
        name = self.name(url)
        if "/del/" in url:
            if name not in self.files:
                raise RuntimeError("calculator error on packet Z seq 4: ER (no such file)")
            self.log.append("-" + name)
            del self.files[name]
            return
        if name == self.reject:
            raise RuntimeError("calculator error on packet D seq 5: PM (rejected)")
        if self.errors:
            error = self.errors.pop(0)
            self.log.append(error)
            raise RuntimeError(f"calculator error on packet D seq 5: {error} (unknown calculator error)")
        self.log.append("+" + name)
        # Files over 64 KB have a longer header, without the mark.
        mark = b"data\x5a" + bytes(1) if b"data\x5a\0" in payload else b"data<DATA>"
        contents = payload.split(mark, 1)[-1][:-3]
        self.files[name] = contents[3:] if mark != b"data<DATA>" else contents


class InstallerTests(unittest.TestCase):
    def run_with(self, calculator, function, *args):
        with mock.patch.object(install, "evo_usb", calculator.client()), \
                mock.patch.object(install, "_send", calculator.put), \
                mock.patch.object(install.time, "sleep"), mock.patch("builtins.print"):
            return function(*args, install.Progress(False))

    def test_names_and_lengths(self):
        self.assertEqual(install._name_tokens("PY2RAM"), install.PY2RAM_TOKENS)
        for bad in ("1abc", "a b", "é"):
            with self.assertRaises(ValueError):
                install._name_tokens(bad)
        self.assertEqual(install._cbor_uint(0x10000), bytes.fromhex("1a00010000"))
        self.assertTrue(install._cbor_bytes(bytes(0x10000)).startswith(bytes.fromhex("5a00010000")))

    def test_store_waits_for_garbage_collection(self):
        calculator = FakeCalculator({"data1": b"old"}, errors=["DR", "ER"])
        self.run_with(calculator, install.store_files, {"data1": b"x" * 100})
        self.assertEqual(calculator.log, ["-data1", "DR", "ER", "+data1"])
        self.assertEqual(calculator.files, {"data1": b"x" * 100})
        with self.assertRaisesRegex(install.InstallError, "DR"):
            self.run_with(FakeCalculator(errors=["DR"] * 9), install.store_files, {"data1": b"x"})

    def test_no_change_without_enough_space(self):
        calculator = FakeCalculator({"data1": bytes(1000)}, free=0x10000)
        with self.assertRaisesRegex(install.InstallError, "No changes were made"):
            self.run_with(calculator, install.store_files, {"data1": bytes(1001)})
        self.assertEqual(calculator.log, [])
        self.run_with(calculator, install.store_files, {"data1": bytes(900)})

    def test_failed_transfer_keeps_the_other_files(self):
        calculator = FakeCalculator({"aaa": b"1", "bbb": b"2"}, reject="aaa")
        with self.assertRaises(install.InstallError):
            self.run_with(calculator, install.store_files, {"aaa": b"x", "bbb": b"y"})
        self.assertEqual(calculator.files, {"bbb": b"2"})

    def doom(self, calculator, function, *args):
        package = {"doom": {"file": "apps/doom.evapp"}}
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            (root / "apps").mkdir()
            (root / "apps/doom.evapp").write_bytes(b"EVAP app")
            (root / "game.wad").write_bytes(make_wad())
            args = [str(root / "game.wad")] if function is install.install_doom else []
            with mock.patch.object(install, "JAILBREAK", root), \
                    mock.patch.object(evopack, "load_package", return_value=package):
                self.run_with(calculator, function, *args)

    def test_doom_install_and_removal(self):
        calculator = FakeCalculator({"dooma": b"EWD1 old", "doomb": b"EWD1 old", "dooms1": b"EVS1 save",
                                     "doom": b"EVAP old", "doomc": b"import doom", "notes": b"mine"})
        self.doom(calculator, install.install_doom)
        self.assertEqual(calculator.log, ["-doom", "-dooma", "-doomb", "+dooma", "+doom"])
        self.doom(calculator, install.remove_doom)
        self.assertEqual(calculator.files, {"doomc": b"import doom", "notes": b"mine"})

    def test_doom_leaves_other_files_alone(self):
        for name in ("doom", "dooma"):
            calculator = FakeCalculator({name: b"import doom"})
            with self.subTest(name=name):
                with self.assertRaisesRegex(install.InstallError, f"named {name.upper()}"):
                    self.doom(calculator, install.install_doom)
                with self.assertRaisesRegex(install.InstallError, "not installed"):
                    self.doom(calculator, install.remove_doom)
                self.assertEqual(calculator.log, [])

    def test_reading_is_tried_again(self):
        for failures, error in ((2, None), (3, "timed out"), (1, "calculator error: BZ")):
            answers = [RuntimeError(error or "timed out")] * failures + [b"contents"]
            client = FakeCalculator().client()
            client._get_request = mock.Mock(side_effect=answers)
            with mock.patch.object(install, "evo_usb", client), \
                    mock.patch.object(install, "abort_transfer", side_effect=OSError):
                if error:
                    with self.assertRaisesRegex(install.InstallError, "could not read DATA1"):
                        install._file_data("data1")
                else:
                    self.assertEqual(install._file_data("data1"), b"contents")

    def test_appvar_files_are_unpacked(self):
        def appvar(contents, kind=0x15):
            var = struct.pack("<H", len(contents)) + contents
            entry = struct.pack("<HHB8sBBH", 13, len(var), kind, b"LEVELS", 0, 0x80, len(var)) + var
            return b"**TI83F*\x1a\x0a\x00" + bytes(42) + struct.pack("<H", len(entry)) + entry + b"xx"

        self.assertEqual(install.unpack_appvar(appvar(b"level data")), b"level data")
        self.assertEqual(install.unpack_appvar(b"plain"), b"plain")
        for bad in (appvar(b"a program", 5), appvar(b"level data")[:80], b"**TI83F*"):
            with self.assertRaises(install.InstallError):
                install.unpack_appvar(bad)

    def test_doom_download_is_checked(self):
        def packed(data):
            out = io.BytesIO()
            with tarfile.open(fileobj=out, mode="w:gz") as archive:
                info = tarfile.TarInfo("doom/doom1.wad")
                info.size = len(data)
                archive.addfile(info, io.BytesIO(data))
            return out.getvalue()

        wad = make_wad()
        good = packed(wad)
        with mock.patch.object(install, "DOOM_WAD_SHA256", hashlib.sha256(wad).hexdigest()), \
                mock.patch("builtins.print"):
            for body, error in ((good, None), (packed(wad + b"x"), "not the expected file"),
                                (good[:len(good) // 2], "could not download"), (b"<html>", "could not download")):
                with self.subTest(error=error), \
                        mock.patch.object(install.urllib.request, "urlopen", return_value=io.BytesIO(body)):
                    if error:
                        with self.assertRaisesRegex(install.InstallError, error):
                            install.download_wad(install.Progress(False))
                    else:
                        self.assertEqual(install.download_wad(install.Progress(False)), wad)

    def test_failed_doom_download_changes_nothing(self):
        package = evopack.load_package(REPO / "jailbreak")
        calculator = FakeCalculator({"doom": b"EVAP old"})
        with mock.patch.object(install.urllib.request, "urlopen", side_effect=OSError("offline")), \
                self.assertRaisesRegex(install.InstallError, "offline"):
            self.run_with(calculator, install.install, package, install.app_choices(package)[-1:])
        self.assertEqual(calculator.log, [])

    def test_doom_is_off_unless_selected(self):
        package = evopack.load_package(REPO / "jailbreak")
        apps = install.app_choices(package)
        for answers, doom in ((["", ], False), ([str(len(apps)), ""], True)):
            with mock.patch("builtins.input", side_effect=answers), mock.patch("builtins.print"):
                chosen = [app["id"] for app in install.select_apps_cli(apps)]
            self.assertEqual("doom" in chosen, doom)
            self.assertEqual(len(chosen), len(apps) - 1 + doom)

    def install(self, calculator, chosen=None):
        package = evopack.load_package(REPO / "jailbreak")
        choices = install.app_choices(package, {n: len(d) for n, d in calculator.files.items()})
        selected = [a for a in choices if (a["id"] in chosen if chosen else a["default"])]
        calculator.log.clear()
        with mock.patch.object(install, "download_wad", return_value=make_wad()), \
                mock.patch.object(install, "LARGEST_SCRIPT", 100), mock.patch("builtins.input"):
            self.run_with(calculator, install.install, package, selected)
        return selected

    def test_order_and_update(self):
        calculator = FakeCalculator({"notes": b"mine"})
        self.install(calculator, ["snake", "doom", "pong"])
        self.assertEqual(calculator.log, ["+dooma", "+doom", "+pong", "+snake", "+evoa", "+evob", "+evoc",
                                          "+evosetup", "+py2ram"])
        # Installing again changes only what EVOSETUP needs. It proposes the same apps.
        selected = self.install(calculator)
        self.assertEqual({a["id"] for a in selected}, {"snake", "doom", "pong"})
        setup = ["-evoa", "-evob", "-evoc", "-evosetup", "-py2ram"]
        self.assertEqual(calculator.log[:5], setup)
        self.assertEqual(calculator.log[5:], ["+evoa", "+evob", "+evoc", "+evosetup", "+py2ram"])
        # An update replaces changed apps, removes deselected ones and keeps Doom's data.
        calculator.files["snake"] = b"EVAP older version"
        calculator.files["doom"] = b"EVAP" + bytes(500)
        with mock.patch.object(install, "download_wad", side_effect=AssertionError):
            self.install(calculator, ["snake", "doom"])
        self.assertEqual(calculator.log[:3], ["-doom", "-snake", "-pong"])
        self.assertEqual(calculator.log[8:10], ["+doom", "+snake"])
        self.assertEqual(calculator.files["notes"], b"mine")
        # Deselecting Doom removes it, without its saved games.
        calculator.files["dooms1"] = b"EVS1 save"
        self.install(calculator, ["snake"])
        self.assertEqual(calculator.log[:2], ["-doom", "-dooma"])
        self.assertTrue({"dooms1", "snake"} < set(calculator.files))

    def test_first_choices(self):
        package = evopack.load_package(REPO / "jailbreak")
        for setup, expected in ((None, 10), (b"version 1.2", 10), (evopack.SETUP_MARK.encode(), 1)):
            files = {"evosetup": setup, "evoa": b"", "snake": b"EVAP"} if setup else {}
            with self.subTest(setup=setup), \
                    mock.patch.object(install, "evo_usb", FakeCalculator(files).client()):
                chosen = [a["id"] for a in install.app_choices(package, install._installed()) if a["default"]]
                self.assertEqual(len(chosen), expected)
                self.assertNotIn("doom", chosen)

    def test_waits_while_the_port_is_gone(self):
        calculator = FakeCalculator({"evosetup": b"version 1.2"})
        client = calculator.client()
        client.reboot = mock.Mock()
        client.get_device_info = mock.Mock(side_effect=[SystemExit("no port"), {}])
        client.get_dynamic_info = mock.Mock(side_effect=[SystemExit("no port"), {}])
        with mock.patch.object(install, "evo_usb", client), mock.patch.object(install.time, "sleep"), \
                mock.patch("builtins.input"), mock.patch("builtins.print"):
            install.restart_old_evoker(install.Progress(False))
            install._wait_for_defrag()
        self.assertEqual((client.get_device_info.call_count, client.get_dynamic_info.call_count), (2, 2))

    def test_failed_checks_change_nothing(self):
        for files, free, error in (({"snake": b"import turtle"}, 3_000_000, "Python file named SNAKE"),
                                   ({}, 0x10000, "not enough archive space")):
            calculator = FakeCalculator(files, free=free)
            with self.subTest(error=error), self.assertRaisesRegex(install.InstallError, error):
                self.install(calculator, ["snake"])
            self.assertEqual(calculator.log, [])

    def test_two_packets_on_the_way(self):
        class Link:
            def __init__(self, answers):
                self.answers, self.waiting, self.most, self.got = answers, [], 0, []

            def write(self, data, timeout=None):
                self.waiting.append(data)
                self.most = max(self.most, len(self.waiting))

            def read(self, timeout=None):
                number, kind, data = self.waiting.pop(0)
                self.got.append((kind, data))
                return (number % 64, *self.answers.get(number, ("Y", b"")))

        def send(answers):
            link = Link(answers)
            client = types.SimpleNamespace(
                connect=lambda: link, release=lambda _: None, S_INIT=b"init", encode=lambda data: data,
                _split_element_aligned=lambda data, size: [data[i:i + size] for i in range(0, len(data), size)],
                file_attr=lambda *a: b"", make_packet=lambda number, kind, data=b"": (number, kind, data),
                parse_packet=lambda raw: raw, transfer_error_text=lambda data: data.decode(),
                _put_request=mock.Mock())
            with mock.patch.object(install, "evo_usb", client), mock.patch.object(install, "bytes", lambda x: x, create=True), \
                    mock.patch.object(install.time, "sleep"):
                try:
                    install._send("url", b"x" * 150_001, 1000)
                except RuntimeError as exc:
                    return link, client, str(exc)
            return link, client, None

        link, client, error = send({})
        self.assertEqual((link.most, error), (2, None))
        self.assertEqual([kind for kind, _ in link.got], ["S", "F", "A"] + ["D"] * 76 + ["Z", "B"])
        self.assertEqual(sum(len(data) for kind, data in link.got if kind == "D"), 150_001)
        client._put_request.assert_not_called()
        self.assertIn("packet D seq 5: DR", send({5: ("E", b"DR")})[2])
        client = send({7: ("N", b"")})[1]
        client._put_request.assert_called_once()

    def test_sizes(self):
        self.assertEqual([install.size_text(n) for n in (999, 6292, 236024, 2_400_000)],
                         ["999 bytes", "6.1 KB", "230 KB", "2.3 MB"])

    def test_old_evoker_is_detected(self):
        old = FakeCalculator({"evosetup": b"# evosetup - old", "dooma": b"EWD1"})
        for function in (install.install_doom,):
            with self.assertRaisesRegex(install.InstallError, "newer EVOKER"):
                self.doom(old, function)
        with self.assertRaisesRegex(install.InstallError, "newer EVOKER"):
            self.run_with(old, install.install_data_files, ["data1=" + __file__])
        self.assertEqual(old.log, [])
        mark = evopack.SETUP_MARK.encode()
        new = FakeCalculator({"evosetup": b"header" + mark + b"\n# evosetup"})
        self.run_with(new, install.install_data_files, ["data1=" + __file__])
        self.assertEqual(new.log, ["+data1"])

    def test_app_names(self):
        image = pathlib.Path(REPO / "jailbreak/apps/snake.evapp")
        self.assertEqual(install._app_file_name(None, pathlib.Path("my-cool_game.evapp")), "mycoolga")
        for bad in ("2048", "toolongname", "a b", ""):
            with self.subTest(name=bad), self.assertRaises(install.InstallError):
                install._app_file_name(bad, image)
        calculator = FakeCalculator({"snake": b"EVAP old"})
        self.run_with(calculator, install.install_app, str(image), None, None, None, None)
        self.assertEqual(calculator.log, ["-snake", "+snake"])
        calculator = FakeCalculator({"snake": b"# EVAP is not an app\n"})
        with self.assertRaisesRegex(install.InstallError, "Python file named SNAKE"):
            self.run_with(calculator, install.install_app, str(image), None, None, None, None)
        self.assertEqual(calculator.log, [])


def make_patch(width, height):
    column = bytes([0, height, 0]) + bytes([5]) * height + b"\0\xff"
    start = 8 + 4 * width
    return struct.pack("<4h", width, height, 0, 0) + \
        struct.pack(f"<{width}I", *[start] * width) + column


def make_wad(extra=()):
    texture = struct.pack("<II8sIHHIH", 1, 8, b"WALL", 0, 64, 64, 0, 1) + struct.pack("<5h", 0, 0, 0, 0, 0)
    maps = {
        "THINGS": struct.pack("<5h", 0, 0, 0, 1, 7),
        "LINEDEFS": struct.pack("<7h", 0, 1, 1, 0, 0, 0, -1),
        "SIDEDEFS": struct.pack("<2h8s8s8sh", 0, 0, b"-", b"-", b"WALL", 0),
        "VERTEXES": struct.pack("<4h", 0, 0, 64, 0),
        "SEGS": struct.pack("<6h", 0, 1, 0, 0, 0, 0),
        "SSECTORS": struct.pack("<2h", 1, 0),
        "NODES": b"",
        "SECTORS": struct.pack("<2h8s8s3h", 0, 128, b"FLOOR", b"FLOOR", 160, 0, 0),
        "REJECT": b"\0",
        "BLOCKMAP": struct.pack("<7h", 0, 0, 1, 1, 5, 0, -1),
    }
    lumps = [("PLAYPAL", bytes(768)), ("PNAMES", struct.pack("<I8s", 1, b"PATCH")),
             ("TEXTURE1", texture), ("E1M1", b""), *maps.items(), ("DSPISTOL", b"sound"),
             ("P_START", b""), ("PATCH", make_patch(64, 64)), ("P_END", b""),
             ("F_START", b""), ("FLOOR", bytes(4096)), ("F_END", b""), *extra]
    body, directory = b"", b""
    for name, data in lumps:
        directory += struct.pack("<II8s", 12 + len(body), len(data), name.encode())
        body += data
    return struct.pack("<4sII", b"IWAD", len(lumps), 12 + len(body)) + body + directory


class WadTests(unittest.TestCase):
    def lumps(self, files):
        where, count, parts, _ = struct.unpack_from("<4I", files[-1], len(files[-1]) - 16)
        self.assertEqual(parts, len(files))
        result = {}
        for i in range(count):
            name, place, size = struct.unpack_from(
                "<8sII", files[where >> 24], (where & 0xFFFFFF) + 16 * i)
            data = files[place >> 24 & 15]
            start = place & 0xFFFFFF
            result[name.rstrip(b"\0").decode()] = data[start:start + size]
        return result

    def test_convert(self):
        files = mkwad.convert(make_wad())
        lumps = self.lumps(files)
        self.assertNotIn("DSPISTOL", lumps)
        self.assertEqual(lumps["FLOOR"], bytes(4096))
        patch = lumps["PATCH"]
        self.assertEqual(struct.unpack_from("<4h", patch), (64, 64, 0, 0))
        # All 64 equal columns share one copy, found by its distance to the patch.
        back = set(struct.unpack_from("<64H", patch, 8))
        self.assertEqual(len(back), 1)
        start = files[0].index(patch) - back.pop()
        self.assertEqual(files[0][start:start + 3], bytes([0, 64, 0]))

    def test_rejects_damaged_files(self):
        wad = make_wad()
        for bad in (b"", b"PK\3\4" + bytes(20), wad[:200], struct.pack("<4sII", b"IWAD", 0, 12)):
            with self.subTest(size=len(bad)), self.assertRaises(mkwad.WadError):
                mkwad.convert(bad)


if __name__ == "__main__":
    unittest.main()
