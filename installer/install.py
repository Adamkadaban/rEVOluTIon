#!/usr/bin/env python3
"""rEVOluTIon installer for TI-84 Evo (OS 7.0.0.3996, 7.1.0.4421, 7.1.0.4404)."""
from __future__ import annotations

import argparse
import contextlib
import hashlib
import importlib.util
import io
import json
import os
import platform
import re
import shutil
import struct
import sys
import tarfile
import tempfile
import time
import urllib.request
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "installer"))
sys.path.insert(0, str(ROOT / "evoker" / "tools"))

import evopack

EVO_USB_COMMIT = "bf74f751a2583ce772cec855b2558e794952e9fc"
EVO_USB_URL = (
    "https://raw.githubusercontent.com/Evo-Programming/evo_usb_py/"
    f"{EVO_USB_COMMIT}/evo_usb.py"
)
EVO_USB_SHA256 = "821c3b742220ecc196775d7b6ac5f268e77b23f4a5bf38de99fe0fa503ab06b8"

PYSERIAL_COMMIT = "0e7634747568547b8a7f9fd0c48ed74f16af4b23"
PYSERIAL_URL = (
    f"https://github.com/pyserial/pyserial/archive/{PYSERIAL_COMMIT}.tar.gz"
)
PYSERIAL_SHA256 = "67feb56c9415adf53d1bb180a7c7dd0cfba5dd0e0ee8750d1d18eca9b7192ea1"


def load_pyserial():
    root_name = f"pyserial-{PYSERIAL_COMMIT}"
    cache = Path(tempfile.gettempdir()) / f"rvo_pyserial_{PYSERIAL_COMMIT[:12]}"
    pkg_root = cache / root_name
    if not (pkg_root / "serial" / "__init__.py").is_file():
        try:
            with urllib.request.urlopen(PYSERIAL_URL, timeout=30) as response:
                data = response.read()
        except Exception as exc:
            raise RuntimeError(
                "Could not download pyserial from its pinned GitHub commit."
            ) from exc
        if hashlib.sha256(data).hexdigest() != PYSERIAL_SHA256:
            raise RuntimeError("Downloaded pyserial failed its integrity check.")
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
            for member in archive.getmembers():
                if not member.name.startswith(root_name + "/"):
                    continue
                rel = member.name[len(root_name) + 1:]
                if not rel or rel.startswith("/") or ".." in Path(rel).parts:
                    continue
                if not (rel == "LICENSE.txt" or rel == "serial" or rel.startswith("serial/")):
                    continue
                target = pkg_root / rel
                if member.isdir():
                    target.mkdir(parents=True, exist_ok=True)
                elif member.isfile():
                    target.parent.mkdir(parents=True, exist_ok=True)
                    source = archive.extractfile(member)
                    if source is not None:
                        target.write_bytes(source.read())
    if not (pkg_root / "serial" / "__init__.py").is_file():
        raise RuntimeError("pyserial archive did not contain the serial package.")
    sys.path.insert(0, str(pkg_root))


def load_evo_usb():
    cache = Path(tempfile.gettempdir()) / f"evo_usb_{EVO_USB_COMMIT[:12]}.py"
    if not cache.exists() or hashlib.sha256(cache.read_bytes()).hexdigest() != EVO_USB_SHA256:
        try:
            with urllib.request.urlopen(EVO_USB_URL, timeout=20) as response:
                data = response.read()
        except Exception as exc:
            raise RuntimeError(
                "Could not download the USB client from its pinned GitHub commit."
            ) from exc
        if hashlib.sha256(data).hexdigest() != EVO_USB_SHA256:
            raise RuntimeError("Downloaded USB client failed its integrity check.")
        cache.write_bytes(data)
    spec = importlib.util.spec_from_file_location("evo_usb", cache)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


evo_usb = None


def init_usb_client() -> None:
    global evo_usb
    if evo_usb is not None:
        return
    if platform.system() == "Windows":
        load_pyserial()
    evo_usb = load_evo_usb()

JAILBREAK = ROOT / "jailbreak"
SUPPORTED_OS = evopack.SUPPORTED_OS
SUPPORTED_OS_VERSIONS = evopack.SUPPORTED_OS_VERSIONS
DEVICE_OS = None

# Archive files carry a header, and the OS needs one free 64 KiB sector to
# collect garbage, which takes a minute or more when the archive is full.
FILE_OVERHEAD = 64
ARCHIVE_SPARE = 0x10000
LARGEST_SCRIPT = 0x10000         # no Python file is this large
LARGEST_SAVE = 0x40000
STORE_TIMEOUT_MS = 30_000
DEFRAG_TIMEOUT_S = 600

FILE_MAGIC = b"EVF1"             # evoker/sdk/app_loader.c
BACKUP_SUFFIX = ".8xpy2"         # what TI's own software calls these files
# Data that can be installed again: Game Boy ROMs and Doom's WAD.
INSTALLED_DATA = (b"EGB1", b"EGB2", b"EWD1")
GAMEBOY_SAVE = re.compile("(gb[0-9a-z]{4})([styz])")
GAMEBOY_APP = "gameboy"
DOOM_APP = "doom"
DOOM_FILES = ["doom" + c for c in "abcdefgh"]
DOOM_SAVES = ["dooms" + c for c in "012345"]
DOOM_DATA_MAGIC = b"EWD1"        # apps/doom/mkwad.py
DOOM_SAVE_MAGIC = b"EVS1"        # apps/doom/src/p_saveg.c
# The shareware game data, as packaged by Debian.
DOOM_WAD_URL = ("https://deb.debian.org/debian/pool/non-free/d/doom-wad-shareware/"
                "doom-wad-shareware_1.9.fixed.orig.tar.gz")
DOOM_WAD_SHA256 = "1d7d43be501e67d927e415e0b8f3e29c3bf33075e859721816f652a526cac771"
DOOM_WAD_LIMIT = 8 << 20
OLD_APP_FILES = ["evp" + c for c in "abcdefghijklmnop"]     # apps up to version 1.2

EVO_CHUNK_NAMES = [f"evo{chr(ord('a') + i)}" for i in range(26)]

# Little-endian 16-bit Evo name tokens for "PY2RAM" ('2' is 0xE403, outside a..z).
PY2RAM_TOKENS = bytes.fromhex("0fe818e803e411e800e80ce8")


def _name_tokens(name: str) -> bytes:
    """Encode an ASCII name as little-endian Evo tokens (a..z -> 0xE800.., 0..9 -> 0xE401..)."""
    out = bytearray()
    for c in name.lower():
        if "a" <= c <= "z":
            out += bytes([ord(c) - ord("a"), 0xE8])
        elif out and "0" <= c <= "9":
            out += bytes([ord(c) - ord("0") + 1, 0xE4])
        else:
            raise ValueError(f"unsupported archive name: {name}")
    return bytes(out)


def _archive_url(name_tokens: bytes, action: str = "xfr", type_id: int = 15) -> str:
    """Build a USB transfer/delete URL for an archived variable (memtarget=1, policy=1 overwrite)."""
    enc = evo_usb.url_encode_name_bytes(name_tokens + b"\x00\x00")
    if action == "del":
        return f"hh01/del/var?name={enc}&type={type_id}"
    return f"hh01/xfr/var?name={enc}&type={type_id}&memtarget=1&policy=1"


def _cbor_uint(n: int) -> bytes:
    """The pinned USB client stops at 16-bit lengths; large apps need 32."""
    return evo_usb.cbor_uint(n) if n < 0x10000 else b"\x1a" + struct.pack(">I", n)


def _cbor_bytes(data: bytes) -> bytes:
    if len(data) < 0x10000:
        return evo_usb.cbor_bytes(data)
    return b"\x5a" + struct.pack(">I", len(data)) + data


def _binary_container(data: bytes, tokens: bytes) -> bytes:
    """Wrap arbitrary bytes in the type-15 CBOR container used for archive transfers."""
    body = b"\xbf"
    body += evo_usb.cbor_text("metaData") + b"\xbf"
    body += evo_usb.cbor_text("type") + evo_usb.cbor_uint(15)
    body += evo_usb.cbor_text("version") + evo_usb.cbor_uint(1)
    body += evo_usb.cbor_text("flags") + evo_usb.cbor_uint(0)
    body += evo_usb.cbor_text("name") + evo_usb.cbor_bytes(tokens + b"\x00\x00")
    body += b"\xff"
    body += evo_usb.cbor_text("version") + evo_usb.cbor_uint(1)
    body += evo_usb.cbor_text("size") + _cbor_uint(len(data))
    body += evo_usb.cbor_text("data") + _cbor_bytes(data)
    body += b"\xff"
    checksum = evo_usb.evo_checksum(body)
    return body + bytes([checksum >> 8, checksum & 0xFF])


def _container_data(container: bytes) -> bytes:
    """The bytes in such a container."""
    try:
        value, end = evo_usb._cbor_decode(container)
        checksum = evo_usb.evo_checksum(container[:end])
        if container[end:end + 2] != bytes([checksum >> 8, checksum & 0xFF]):
            raise ValueError
        return bytes(value["data"])
    except (ValueError, KeyError, TypeError, IndexError) as exc:
        raise InstallError("a file in the backup is damaged. No changes were made") from exc


def _source_container(name: str, source: str, tokens: bytes | None = None) -> bytes:
    appvar = evo_usb.build_appvar(name.upper(), source)
    if tokens is None:
        tokens = _name_tokens(name)
    return _binary_container(appvar, tokens)


def _wait_for_defrag() -> None:
    """Wait until the calculator answers again after "defrag initiated" (DR)."""
    deadline = time.monotonic() + DEFRAG_TIMEOUT_S
    while True:
        time.sleep(1)
        try:
            evo_usb.get_dynamic_info()
            return
        except (Exception, SystemExit):         # evo_usb exits if the port is gone
            if time.monotonic() > deadline:
                raise


def size_text(size: int) -> str:
    return f"{size} bytes" if size < 1000 else f"{size / 1024:.1f} KB" if size < 100_000 \
        else f"{size / 1024:.0f} KB" if size < 1_000_000 else f"{size / 1048576:.1f} MB"


def abort_transfer() -> None:
    """End a transfer that was cut off. The calculator takes no other one until then."""
    link = evo_usb.connect()
    try:
        link.write(evo_usb.make_packet(0, "E", b"aborted"), timeout=2000)
    finally:
        evo_usb.release(link)
    time.sleep(0.5)


def _send(url: str, payload: bytes, timeout: int) -> None:
    """Send one file with two packets on the way, the most that the calculator takes.

    evo_usb waits for the answer to each packet, which takes a third longer.
    """
    chunks = evo_usb._split_element_aligned(evo_usb.encode(payload), 2000)
    attributes = (evo_usb.file_attr('"', "B8") + evo_usb.file_attr("1", str(len(payload))) +
                  evo_usb.file_attr("@"))
    packets = [("S", evo_usb.S_INIT), ("F", url.encode()), ("A", attributes),
               *(("D", chunk) for chunk in chunks), ("Z", b""), ("B", b"")]
    link = evo_usb.connect()
    try:
        sent = 0
        for answered, (kind, _) in enumerate(packets):
            window = 2 if kind == "D" else 1
            while sent < len(packets) and sent < answered + window and \
                    (sent == answered or packets[sent][0] == "D"):
                link.write(evo_usb.make_packet(sent, *packets[sent]), timeout=timeout)
                sent += 1
            sequence, answer, data = evo_usb.parse_packet(bytes(link.read(timeout=timeout)))
            if answer == "E":
                raise RuntimeError(f"calculator error on packet {kind} seq {answered}: "
                                   f"{evo_usb.transfer_error_text(data)}")
            if answer != "Y" or sequence != answered % 64:
                break
        else:
            return
    finally:
        evo_usb.release(link)
    abort_transfer()
    evo_usb._put_request(url, payload, timeout=timeout)


def _store(url: str, container: bytes) -> None:
    """Store one archive file.

    With too little clean space the OS refuses the transfer (DR), collects its
    garbage and expects the file again afterwards. Right after deleting files it
    sometimes answers ER, and takes the same file a moment later.
    """
    for attempt in range(4):
        try:
            _send(url, container, STORE_TIMEOUT_MS)
            return
        except RuntimeError as exc:
            if attempt == 3 or not evo_usb.is_raw_transfer_error(str(exc), ("DR", "ER")):
                raise
            defrag = evo_usb.is_raw_transfer_error(str(exc), ("DR",))
        if defrag:
            print(("\n" if interactive_session() else "") +
                  "  The calculator is making room in its archive. Do not turn it off...",
                  flush=True)
        _wait_for_defrag()


def store_archive_container(name_tokens: bytes, container: bytes, type_id: int = 15) -> None:
    _store(_archive_url(name_tokens, "xfr", type_id), container)


def delete_archive_name(name_tokens: bytes, type_id: int = 15) -> bool:
    """Returns whether the file was there."""
    try:
        evo_usb._put_request(_archive_url(name_tokens, "del", type_id), b"\x00")
        return True
    except Exception:
        return False


class InstallError(RuntimeError):
    pass


class Color:
    enabled = False

    @classmethod
    def init(cls):
        cls.enabled = bool(sys.stdout.isatty() and not os.environ.get("NO_COLOR"))
        if cls.enabled and platform.system() == "Windows":
            try:
                os.system("")
            except Exception:
                pass

    @classmethod
    def paint(cls, code, text):
        if not cls.enabled:
            return text
        return f"\x1b[{code}m{text}\x1b[0m"


def bold(text):
    return Color.paint("1", text)


def dim(text):
    return Color.paint("2", text)


def cyan(text):
    return Color.paint("36", text)


def green(text):
    return Color.paint("1;32", text)


def red(text):
    return Color.paint("1;31", text)


def reverse(text):
    return Color.paint("7", text)


def clear_screen():
    if Color.enabled:
        sys.stdout.write("\x1b[H\x1b[2J")
    else:
        sys.stdout.write("\n")
    sys.stdout.flush()


def show_cursor():
    if Color.enabled:
        sys.stdout.write("\x1b[?25h")
        sys.stdout.flush()


def hide_cursor():
    if Color.enabled:
        sys.stdout.write("\x1b[?25l")
        sys.stdout.flush()


def page_header(subtitle=""):
    lines = [
        "",
        "  " + bold(cyan("rEVOluTIon")) + "  " + dim("TI-84 Evo installer"),
    ]
    if subtitle:
        lines.append("  " + dim(subtitle))
    lines.append("  " + dim("-" * 54))
    lines.append("")
    return lines


def draw(lines):
    clear_screen()
    sys.stdout.write("\n".join(lines) + "\n")
    sys.stdout.flush()


class KeyReader:
    def __enter__(self):
        self.saved = None
        if platform.system() != "Windows":
            import termios
            import tty
            self.termios = termios
            self.fd = sys.stdin.fileno()
            self.saved = termios.tcgetattr(self.fd)
            tty.setcbreak(self.fd)
        return self

    def __exit__(self, exc_type, exc, tb):
        if self.saved is not None:
            self.termios.tcsetattr(self.fd, self.termios.TCSADRAIN, self.saved)
            self.saved = None

    def read(self):
        if platform.system() == "Windows":
            import msvcrt
            ch = msvcrt.getwch()
            if ch in ("\x00", "\xe0"):
                code = msvcrt.getwch()
                return {
                    "H": "up", "P": "down", "K": "left", "M": "right",
                    "I": "pagedown", "G": "pageup",
                }.get(code, "")
        else:
            fd = sys.stdin.fileno()
            ch = os.read(fd, 1)
            if not ch:
                return "quit"
            if ch == b"\x1b":
                import select
                if not select.select([fd], [], [], 0.025)[0]:
                    return "escape"
                nxt = os.read(fd, 1)
                if nxt not in (b"[", b"O"):
                    return "escape"
                code = os.read(fd, 1)
                if code in (b"5", b"6"):
                    os.read(fd, 1)
                return {
                    b"A": "up", b"B": "down", b"C": "right", b"D": "left",
                    b"Z": "backtab",
                }.get(code, "")
            if ch == b"\x03":
                raise KeyboardInterrupt
            ch = ch.decode("latin1")
        if ch in ("\r", "\n"):
            return "enter"
        if ch in (" ",):
            return "space"
        if ch == "\x1b":
            return "escape"
        if ch in ("\x7f", "\b"):
            return "backspace"
        if ch == "\t":
            return "tab"
        if len(ch) == 1:
            return ch.lower()
        return ""


def interactive_session():
    return sys.stdin.isatty() and sys.stdout.isatty()


def warning_page(os_version):
    accepted = False
    hint = ""
    with KeyReader() as keys:
        while True:
            lines = page_header("Before you continue")
            lines += [
                "  " + bold("Found TI-84 Evo") + "  " + dim("OS " + os_version)
                + "  " + green("supported"),
                "",
                "  This uses an exploit to load EVOKER into RAM. EVOKER is kept in the",
                "  archive so you can run EVOSETUP again after a reboot. It is not",
                "  affiliated with Texas Instruments.",
                "  Back up important files first. Use at your own risk.",
                "",
                "  " + cyan(">") + f" [{'x' if accepted else ' '}] I understand and accept responsibility",
                "",
                "  " + dim("Space toggle   Enter continue   Q quit"),
            ]
            if hint:
                lines += ["", "  " + red(hint)]
            draw(lines)
            key = keys.read()
            if key in ("q", "escape", "quit"):
                return False
            if key == "space":
                accepted = not accepted
                hint = ""
            elif key == "enter":
                if accepted:
                    return True
                hint = "Press Space to accept responsibility first."


def _has_doom(existing: dict[str, int]) -> bool:
    return existing.get(DOOM_APP, 0) > LARGEST_SCRIPT


def app_choices(package: dict, existing: dict[str, int] | None = None) -> list[dict]:
    """The lines of the app list. An update starts with the apps that are installed.

    Doom fills most of the archive, so it starts off.
    """
    existing = existing or {}
    update = "evosetup" in existing
    apps = [dict(app, default=app["id"] in existing or not update) for app in package["apps"]]
    if "doom" in package:
        there = update and _has_doom(existing)
        apps.append({"id": DOOM_APP, "title": "DOOM", "default": there,
                     "desc": "Classic 1993 FPS" +
                             ("" if there else " (2.6 MB, downloads the game data)")})
    if update:
        for app in apps:
            app["desc"] += " (installed)" if app["default"] else ""
    return apps


def select_apps_tui(apps):
    chosen = [app.get("default", True) for app in apps]
    cursor = 0
    hint = ""
    with KeyReader() as keys:
        while True:
            lines = page_header("Choose apps for EVOKER")
            lines.append("  " + dim("Space select   Up/Down move   A all   N none   Enter continue   Q quit"))
            lines.append("")
            for i, app in enumerate(apps):
                mark = "x" if chosen[i] else " "
                row = f"[{mark}] {app['title']:<12} {app['desc']}"
                if i == cursor:
                    lines.append("  " + reverse(" > " + row))
                else:
                    lines.append("    " + row)
            lines += [
                "",
                f"  Selected: {sum(chosen)} of {len(apps)}",
            ]
            if hint:
                lines += ["", "  " + red(hint)]
            draw(lines)
            key = keys.read()
            if key in ("q", "escape", "quit"):
                return None
            if key in ("up", "w"):
                cursor = (cursor - 1) % len(apps)
                hint = ""
            elif key in ("down", "s"):
                cursor = (cursor + 1) % len(apps)
                hint = ""
            elif key == "space":
                chosen[cursor] = not chosen[cursor]
                hint = ""
            elif key == "a":
                chosen = [True] * len(apps)
                hint = ""
            elif key == "n":
                chosen = [False] * len(apps)
                hint = ""
            elif key == "enter":
                if not any(chosen):
                    hint = "Select at least one app."
                else:
                    return [app for i, app in enumerate(apps) if chosen[i]]


def confirm_tui(selected):
    titles = ", ".join(a["title"] for a in selected)
    with KeyReader() as keys:
        while True:
            lines = page_header("Ready to install")
            lines += [
                f"  EVOKER will include {len(selected)} app(s):",
                "  " + titles,
                "",
                "  " + dim("Enter install   Q cancel"),
            ]
            draw(lines)
            key = keys.read()
            if key == "enter":
                return True
            if key in ("q", "escape", "quit"):
                return False


class Progress:
    def __init__(self, tty):
        self.tty = tty
        self.transient = False

    def begin(self, message):
        if not self.tty:
            print(message, flush=True)
            return
        sys.stdout.write("\r\x1b[2K  " + cyan("...") + "  " + message)
        sys.stdout.flush()
        self.transient = True

    def done(self, message):
        if not self.tty:
            print("OK: " + message, flush=True)
            return
        if self.transient:
            sys.stdout.write("\r\x1b[2K")
        sys.stdout.write("  " + green("OK") + "  " + message + "\n")
        sys.stdout.flush()
        self.transient = False

    def ask(self, message, prompt="Press Enter when done: "):
        show_cursor()
        if self.tty:
            if self.transient:
                sys.stdout.write("\r\x1b[2K")
            sys.stdout.write("  " + cyan("?") + "  " + message + "\n")
            sys.stdout.write("  " + prompt)
            sys.stdout.flush()
        else:
            print(message, flush=True)
            sys.stdout.write(prompt)
            sys.stdout.flush()
        try:
            input()
        except EOFError as exc:
            raise InstallError("input ended while waiting for confirmation") from exc
        if self.tty:
            hide_cursor()


def select_apps_cli(apps):
    chosen = [app.get("default", True) for app in apps]
    print("\nChoose apps for EVOKER:")
    while True:
        for i, app in enumerate(apps):
            mark = "x" if chosen[i] else " "
            print(f"  {i + 1}. [{mark}] {app['title']} - {app['desc']}")
        answer = input(
            "\nToggle app numbers (e.g. 3 7), 'a' all, 'n' none, Enter to continue: "
        ).strip()
        if not answer:
            if any(chosen):
                break
            print("Select at least one app.")
            continue
        if answer.lower() == "a":
            chosen = [True] * len(apps)
        elif answer.lower() == "n":
            chosen = [False] * len(apps)
        else:
            parts = [p for p in re.split(r"[\s,]+", answer) if p]
            if not parts or any(not p.isdigit() or not 1 <= int(p) <= len(apps) for p in parts):
                print("Enter app numbers from the list.")
                continue
            for p in parts:
                idx = int(p) - 1
                chosen[idx] = not chosen[idx]
    return [app for i, app in enumerate(apps) if chosen[i]]


def _read(request):
    """Ask the calculator for something, and again if it does not answer."""
    for _ in range(2):
        try:
            return request()
        except Exception as exc:
            if "calculator error" in str(exc):
                raise
        with contextlib.suppress(Exception):
            abort_transfer()
    return request()


def _file_data(name: str) -> bytes:
    """Contents of a calculator file."""
    url = f"hh01/get/hh01/xfr/var?name={evo_usb.url_encode_name_bytes(_name_tokens(name))}&type=15"
    try:
        value, _ = evo_usb._cbor_decode(_read(lambda: evo_usb._get_request(url)))
        return bytes(value["data"])
    except Exception as exc:
        raise InstallError(f"could not read {name.upper()} from the calculator: "
                           f"{_usb_reason(exc)}") from exc


def _contents(data: bytes) -> bytes:
    """A file without the header that EVOKER puts before what an app writes."""
    return data[16:] if data.startswith(FILE_MAGIC) else data


def _is_app_file(name: str) -> bool:
    """Whether an existing calculator file is an EVOKER app."""
    return _file_data(name).startswith(evopack.APP_MAGIC)


def _is_doom_file(name: str, size: int) -> bool:
    if name == DOOM_APP:
        return size > LARGEST_SCRIPT or _is_app_file(name)
    magic = DOOM_SAVE_MAGIC if name in DOOM_SAVES else DOOM_DATA_MAGIC
    return size > LARGEST_SCRIPT or _contents(_file_data(name)).startswith(magic)


def _old_evoker() -> bool:
    """Whether the calculator has an EVOKER up to version 1.2.

    The OS moves its memory when files are deleted, and those versions crash then.
    """
    return ("evosetup" in _archive_files() and
            evopack.SETUP_MARK.encode() not in _file_data("evosetup"))


def _installed() -> dict[str, int]:
    """Files to preselect apps by. Up to version 1.2, apps had other names."""
    return {} if _old_evoker() else _archive_files()


def _need_new_evoker() -> None:
    if _old_evoker():
        raise InstallError("this needs a newer EVOKER. Run the installer without options first")


def restart_old_evoker(ui: Progress) -> None:
    """Clear an old EVOKER from RAM before its files are replaced."""
    if not _old_evoker():
        return
    ui.ask("This replaces an older EVOKER. The calculator has to restart first, which "
           "clears its RAM. Archive everything in RAM that you want to keep.")
    ui.begin("Restarting the calculator...")
    with contextlib.redirect_stdout(None):
        evo_usb.reboot()
    time.sleep(5)
    deadline = time.monotonic() + 90
    while True:
        try:
            evo_usb.get_device_info()
            break
        except (Exception, SystemExit) as exc:
            if time.monotonic() > deadline:
                raise InstallError("the calculator did not come back. Turn it on and "
                                   "run the installer again") from exc
            time.sleep(2)
    ui.done("Restarted the calculator")


def _same_file(name: str, data: bytes, existing: dict[str, int]) -> bool:
    return existing.get(name) == len(data) and _file_data(name) == data


def _doom_data(existing: dict[str, int]) -> list[str]:
    """Doom's data files on the calculator, if they are complete."""
    names = [name for name in DOOM_FILES if existing.get(name, 0) > LARGEST_SCRIPT]
    if not names:
        return []
    last = _file_data(names[-1])
    count = struct.unpack_from("<I", last, len(last) - 8)[0]
    return names if last.startswith(DOOM_DATA_MAGIC) and names == DOOM_FILES[:count] else []


def install(package: dict, selected: list[dict], ui: Progress) -> None:
    """Install or update EVOKER with the selected apps.

    The OS makes room in the archive by moving everything that was stored after the
    first deleted file, which takes over a minute for Doom's data. So the files that
    change least are stored first, and files that are the same stay where they are.
    """
    script_name = "evosetup"
    target_os = DEVICE_OS or SUPPORTED_OS
    chosen = {app["id"] for app in selected}
    # Get everything that can fail out of the way before changing the calculator.
    existing = _archive_files()
    try:
        _, modules, source = evopack.build_install_payload(
            JAILBREAK, package, os_version=target_os)
        module_type = evopack.profiles.module_type_for_os(target_os)
        files = {app["id"]: (JAILBREAK / app["file"]).read_bytes()
                 for app in package["apps"] if app["id"] in chosen}
    except Exception as exc:
        raise InstallError(f"Could not prepare installer payload: {exc}") from exc
    if DOOM_APP in chosen:
        there = _doom_data(existing)
        doom = {DOOM_APP: (JAILBREAK / package["doom"]["file"]).read_bytes()} if there \
            else prepare_doom(package, None, ui)
        check_doom_names(doom, existing)
        files = {**doom, **files}
    names = [*(app["id"] for app in package["apps"]), *OLD_APP_FILES]
    stored = {name: _file_data(name) for name in {*names, *files} if name in existing}
    apps = [name for name in names if stored.get(name, b"").startswith(evopack.APP_MAGIC)]
    for name in names:
        if name in files and name in stored and name not in apps:
            raise InstallError(f"the calculator has a Python file named {name.upper()}. "
                               "Rename it first. No changes were made.")
    same = [name for name, data in files.items() if stored.get(name) == data]
    old = [name for name in apps if name not in files]
    if DOOM_APP in chosen:
        old += [name for name in DOOM_FILES if name in existing and name not in files and
                not there and _is_doom_file(name, existing[name])]
    elif "doom" in package and _has_doom(existing):         # deselected; saved games stay
        old += [name for name in [DOOM_APP, *DOOM_FILES] if name in existing and
                _is_doom_file(name, existing[name])]
    script = _source_container(script_name, source)
    sizes = {name: len(data) for name, data in files.items() if name not in same}
    check_space({**sizes, "evosetup": len(script), **{name: len(raw) for name, raw in modules}},
                existing, tuple(old))
    try:
        restart_old_evoker(ui)
        ui.begin("Removing old files...")
        for name in [*sizes, *old]:
            if name in existing:
                delete_archive_name(_name_tokens(name))
        for kind in {module_type, 15}:
            for name in EVO_CHUNK_NAMES:            # they have no gaps
                if not delete_archive_name(_name_tokens(name), kind):
                    break
        delete_archive_name(_name_tokens(script_name))
        delete_archive_name(PY2RAM_TOKENS)
        ui.done("Removed old files")
        for name in sizes:
            _store_file(name, files[name], ui)
        if same:
            ui.done(f"{len(same)} file(s) were up to date: " + ", ".join(n.upper() for n in same))
        ui.begin("Storing EVOKER...")
        for mod, raw in modules:
            tokens = _name_tokens(mod)
            if module_type == 18:
                # 7.1 MPY modules (wire type 18) carry their name in the CBOR
                # metadata; the named-URL transfer path only supports type 15.
                _store("hh01/xfr/var?memtarget=1&policy=1", raw)
            else:
                store_archive_container(tokens, raw, module_type)
        store_archive_container(_name_tokens(script_name), script)
        # PY2RAM tells the Python File Manager which archived scripts/modules to
        # copy into RAM on open (it consumes PY2RAM; post_install recreates it).
        py2ram_source = "".join(
            f"#{name}\r\n" for name in [script_name.upper()] + [m.upper() for m, _ in modules]
        )
        store_archive_container(
            PY2RAM_TOKENS,
            _source_container("PY2RAM", py2ram_source, PY2RAM_TOKENS),
        )
        ui.done(f"Stored EVOKER ({size_text(len(script) + sum(len(raw) for _, raw in modules))})")

        ui.ask(
            "On the calculator, open the Python App, select EVOSETUP, "
            "and press Enter to run it. Press Enter here once it finishes and "
            "you are back on the home grid."
        )
        ui.done("EVOKER installer finished")
    except InstallError:
        raise
    except Exception as exc:
        raise InstallError(f"USB communication failed: {_usb_reason(exc)}") from exc


def _usb_reason(exc: Exception) -> str:
    if evo_usb.is_raw_transfer_error(str(exc), ("BZ",)):
        return "the calculator is busy. Close the open app and try again"
    return str(exc)


def _archive_files() -> dict[str, int]:
    """Names and sizes of the calculator's Python-type files."""
    try:
        entries = _read(evo_usb.list_files)
    except Exception as exc:
        raise InstallError(f"could not read calculator directory: {_usb_reason(exc)}") from exc
    return {
        str(entry.get("name", "")).lower(): int(entry.get("size", 0))
        for entry in entries
        if entry.get("type") == 15
    }


def _app_file_name(name: str | None, path: Path) -> str:
    """The app's archive file name: the one given, or made from the file name."""
    if name is None:
        name = re.sub(r"[^A-Za-z0-9]", "", path.stem)[:8]
    if not evopack.is_file_name(name):
        raise InstallError("app names have 1 to 8 letters or digits and start with a letter; "
                           "choose one with --name")
    return name.lower()


def install_app(app_file: str, title: str | None, desc: str | None,
                icon: str | None, name: str | None, ui: Progress) -> None:
    path = Path(app_file)
    try:
        raw = path.read_bytes()
    except OSError as exc:
        raise InstallError(f"could not read app file: {exc}") from exc
    if raw.startswith(evopack.APP_MAGIC):
        if title is not None or desc is not None or icon is not None:
            raise InstallError("--title, --desc, and --icon cannot be used with a .evapp file")
        try:
            data = evopack.validate_app_package(raw)
        except ValueError as exc:
            raise InstallError(str(exc)) from exc
    else:
        if not title:
            title = path.stem.replace("_", " ").upper() or "APP"
        desc = desc or ""
        try:
            data = evopack.build_app_package(raw, title, desc, icon)
        except ValueError as exc:
            raise InstallError(str(exc)) from exc
    name = _app_file_name(name, path)
    label = data[12:28].split(b"\0", 1)[0].decode("ascii", "replace")
    tokens = _name_tokens(name)
    try:
        ui.begin(f"Installing {label}...")
        if name in _archive_files():
            if not _is_app_file(name):
                raise InstallError(f"the calculator has a Python file named {name.upper()}. "
                                   "Rename it, or choose another app name with --name")
            delete_archive_name(tokens)
        store_archive_container(tokens, _binary_container(data, tokens))
        ui.done(f"Installed {label} as {name.upper()} ({size_text(len(data))})")
    except InstallError:
        raise
    except Exception as exc:
        raise InstallError(f"USB communication failed: {_usb_reason(exc)}") from exc


def check_space(sizes: dict[str, int], existing: dict[str, int], old: tuple = ()) -> None:
    """Fail if the files do not fit once those they replace, and `old`, are gone."""
    try:
        free = int(evo_usb.get_dynamic_info()["archive"])
    except Exception as exc:
        raise InstallError(f"could not read free archive space: {_usb_reason(exc)}") from exc
    free += sum(existing[name] for name in existing if name in sizes or name in old)
    need = sum(size + FILE_OVERHEAD for size in sizes.values()) + ARCHIVE_SPARE
    if need > free:
        raise InstallError(
            f"not enough archive space: {need // 1024} KB needed, {free // 1024} KB free. "
            "Delete some files on the calculator and try again. No changes were made.")


def _store_file(name: str, data: bytes, ui: Progress) -> None:
    tokens = _name_tokens(name)
    ui.begin(f"Storing {name.upper()} ({size_text(len(data))})...")
    store_archive_container(tokens, _binary_container(data, tokens))
    ui.done(f"Stored {name.upper()} ({size_text(len(data))})")


def store_files(files: dict[str, bytes], ui: Progress, old: tuple = ()) -> None:
    """Store raw archive files by name, replacing files of the same name.

    Everything is checked before the first change. The files in `old` are all
    deleted first; other old copies only when their replacement is sent.
    """
    for name, data in files.items():
        if not evopack.is_file_name(name):
            raise InstallError(f"{name}: file names have 1 to 8 letters or digits "
                               "and start with a letter")
        if not data:
            raise InstallError(f"{name}: file is empty")
    existing = _archive_files()
    check_space({name: len(data) for name, data in files.items()}, existing, old)
    try:
        for name in old:
            delete_archive_name(_name_tokens(name))
        for name, data in files.items():
            tokens = _name_tokens(name)
            if name not in old and _same_file(name, data, existing):
                ui.done(f"{name.upper()} is up to date")
                continue
            if name in existing and name not in old:
                delete_archive_name(tokens)
            _store_file(name, data, ui)
    except Exception as exc:
        raise InstallError(f"USB communication failed: {_usb_reason(exc)}") from exc


def unpack_appvar(data: bytes) -> bytes:
    """Contents of a CE AppVar file (.8xv), or other data as it is."""
    if not data.startswith(b"**TI83F*"):
        return data
    # A 55-byte header, then one entry: its header size, data size, type and name.
    entry = 55
    if len(data) < entry + 21 or data[entry + 4] != 0x15:
        raise InstallError("only .8xv files with one AppVar can be installed")
    start = entry + 2 + int.from_bytes(data[entry:entry + 2], "little") + 2
    size = int.from_bytes(data[start:start + 2], "little")
    if start + 2 + size > len(data):
        raise InstallError("the .8xv file is damaged")
    return data[start + 2:start + 2 + size]


def install_data_files(specs: list[str], ui: Progress) -> None:
    _need_new_evoker()
    files = {}
    for spec in specs:
        name, separator, path = spec.partition("=")
        if not separator or not name or not path:
            raise InstallError("--file needs NAME=PATH")
        try:
            files[name.lower()] = unpack_appvar(Path(path).read_bytes())
        except OSError as exc:
            raise InstallError(f"could not read data file: {exc}") from exc
    store_files(files, ui)


def _load_converter(path: str):
    spec = importlib.util.spec_from_file_location(Path(path).stem, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _load_mkwad():
    return _load_converter("apps/doom/mkwad.py")


def install_game(rom: str, title: str | None, ui: Progress) -> None:
    """Store a ROM for the Game Boy app, and the app if it is missing. Saves stay."""
    _need_new_evoker()
    if "evosetup" not in _archive_files():
        raise InstallError("EVOKER is not installed. Run the installer without options first")
    mkrom = _load_converter("apps/gameboy/mkrom.py")
    try:
        data = mkrom.read_rom(rom)
        files = mkrom.convert(data, title)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        raise InstallError(f"could not convert {rom}: {exc}") from exc
    if GAMEBOY_APP not in _archive_files():
        install_app(str(JAILBREAK / "apps/gameboy.evapp"), None, None, None, GAMEBOY_APP, ui)
    # The first part goes last: the app lists a game once that is there.
    store_files({name.lower(): files[name] for name in sorted(files, reverse=True)}, ui)


def remove_game(rom: str, ui: Progress) -> None:
    mkrom = _load_converter("apps/gameboy/mkrom.py")
    try:
        start = mkrom.game_id(mkrom.read_rom(rom)).lower()
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        raise InstallError(f"could not read {rom}: {exc}") from exc
    names = [name for name in _archive_files() if name.startswith(start) and len(name) == len(start) + 1]
    if not names:
        raise InstallError("this game is not on the calculator")
    saves = any(name[-1] in "styz" for name in names)
    ui.begin("Removing the game...")
    for name in names:
        delete_archive_name(_name_tokens(name))
    if set(names) & set(_archive_files()):
        raise InstallError("could not delete all of its files")
    ui.done("Removed the game" + (" and its saves" if saves else ""))


def _is_saved_data(name: str, data: bytes) -> bool:
    """Whether an app wrote this file. Python programs and AppVars start with 0x13."""
    if name in ("evosetup", "py2ram") or name in EVO_CHUNK_NAMES:
        return False
    return not _contents(data).startswith((evopack.APP_MAGIC, *INSTALLED_DATA, b"\x13"))


def _game_saves(files: dict[str, bytes]) -> dict[str, bytes]:
    """Battery saves by game id, from the newer of a game's two files."""
    newest = {}
    mkrom = _load_converter("apps/gameboy/mkrom.py")
    for name, data in files.items():
        match = GAMEBOY_SAVE.fullmatch(name)
        save = mkrom.read_save(_contents(data)) if match and match[2] in "st" else None
        if save and (match[1] not in newest or save[0] > newest[match[1]][0]):
            newest[match[1]] = save
    return {game: memory for game, (_, memory) in newest.items()}


def backup(folder: str, ui: Progress) -> None:
    """Copy saves, scores and settings to a folder, and Game Boy saves also as .sav files."""
    existing = _archive_files()
    path = Path(folder or time.strftime("evoker-backup-%Y-%m-%d-%H%M%S"))
    if path.exists() and (not path.is_dir() or any(path.iterdir())):
        raise InstallError(f"{path} exists already. Choose a new folder")
    ui.begin("Reading the calculator...")
    # The large files are games and apps, which take long to read.
    skip = [name for name, size in existing.items() if size > LARGEST_SAVE or size > LARGEST_SCRIPT
            and (name in DOOM_FILES or re.fullmatch("gb[0-9a-z]{4}[a-r]", name))]
    files = {}
    for name in existing:
        # Apps cannot write other names, but TI's own files have some.
        if name not in skip and evopack.is_file_name(name):
            data = _file_data(name)
            if _is_saved_data(name, data):
                files[name] = data
    missing = "If a save is missing, open its game once in EVOKER and back up again"
    if not files:
        raise InstallError(f"there are no saves on the calculator. {missing}")
    mkrom = _load_converter("apps/gameboy/mkrom.py")
    saves, unsaved = {}, []
    for game, memory in _game_saves(files).items():
        rom = _file_data(game + "a") if game + "a" in existing else b""
        parts = mkrom.sav_files(rom, memory)
        if not parts:
            unsaved.append(game.upper())
        for title, part in parts.items():
            title = title or game.upper()
            saves[title if title not in saves else f"{title} {game.upper()}"] = part
    # The folder gets its name once everything is in it, so it is never half a backup.
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=path.parent) as unfinished:
            part = Path(unfinished) / "backup"
            part.mkdir()
            for name, data in files.items():
                container = _binary_container(data, _name_tokens(name))
                (part / (name.upper() + BACKUP_SUFFIX)).write_bytes(container)
            for title, data in saves.items():
                (part / (title + ".sav")).write_bytes(data)
            if path.exists():
                path.rmdir()
            part.rename(path)
    except OSError as exc:
        raise InstallError(f"could not write the backup: {exc}") from exc
    ui.done(f"Saved {len(files)} file{'s' * (len(files) > 1)} to {path.resolve()}")
    for title in saves:
        ui.done(f"{title}.sav works in other Game Boy emulators")
    if unsaved:
        ui.done(f"No .sav file for {', '.join(unsaved)}: nothing was saved in the game itself yet")
    print(("  " if ui.tty else "") + missing + ".")


def restore(folder: str, ui: Progress) -> None:
    """Put a backup's files back, and make the games start from them."""
    _need_new_evoker()
    files = {}
    try:
        paths = sorted(p for p in Path(folder).iterdir() if p.name.lower().endswith(BACKUP_SUFFIX))
        for path in paths:
            name = path.name[:-len(BACKUP_SUFFIX)].lower()
            files[name] = _container_data(path.read_bytes())
            if not evopack.is_file_name(name) or not _is_saved_data(name, files[name]):
                raise InstallError(f"{path.name} is not a save from a backup")
    except OSError as exc:
        raise InstallError(f"could not read the backup: {exc}") from exc
    if not files:
        raise InstallError(f"there is no backup in {folder}")
    existing = _archive_files()
    # The app starts from the newest of a game's S, T and Y files, so none may be left
    # over. It loads Z, the saved state, only when asked.
    games = {name[:-1] for name in files if GAMEBOY_SAVE.fullmatch(name) and name[-1] != "z"}
    newer = [name for name in existing if name not in files and
             GAMEBOY_SAVE.fullmatch(name) and name[-1] != "z" and name[:-1] in games]
    replaced = [name for name in existing if name in files]
    if replaced or newer:
        ui.ask(" ".join(f"{what}: {', '.join(sorted(names)).upper()}." for what, names in
                        (("Files that will be replaced", replaced),
                         ("Newer saves that will be deleted", newer)) if names),
               "Press Enter to continue, or Ctrl+C to cancel: ")
    again = "Some files may be missing. Run the same --restore again"
    try:
        store_files(files, ui)
        for name in newer:
            delete_archive_name(_name_tokens(name))
        if set(newer) & set(_archive_files()):
            raise InstallError("could not delete the newer saves")
    except KeyboardInterrupt:
        raise InstallError(f"cancelled. {again}") from None
    except InstallError as exc:
        if "No changes were made" in str(exc):
            raise
        raise InstallError(f"{exc}. {again}") from exc
    ui.done(f"Restored {len(files)} file{'s' * (len(files) > 1)}")


def download_wad(ui: Progress) -> bytes:
    """The shareware DOOM1.WAD, checked against its known hash."""
    ui.begin("Downloading the Doom shareware data...")
    try:
        with urllib.request.urlopen(DOOM_WAD_URL, timeout=60) as response:
            packed = response.read(DOOM_WAD_LIMIT)
        with tarfile.open(fileobj=io.BytesIO(packed), mode="r:gz") as archive:
            for member in archive:
                if member.isfile() and member.size < DOOM_WAD_LIMIT:
                    data = archive.extractfile(member).read()
                    if hashlib.sha256(data).hexdigest() == DOOM_WAD_SHA256:
                        ui.done(f"Downloaded DOOM1.WAD ({size_text(len(data))})")
                        return data
    except (OSError, EOFError, zlib.error, tarfile.TarError) as exc:
        raise InstallError(f"could not download the Doom data: {exc}. Try again, or use "
                           "--doom with your own DOOM1.WAD") from exc
    raise InstallError("the downloaded Doom data is not the expected file. "
                       "Use --doom with your own DOOM1.WAD")


def install_doom(wad: str | None, ui: Progress) -> None:
    _need_new_evoker()
    try:
        package = evopack.load_package(JAILBREAK)
    except Exception as exc:
        raise InstallError(f"Installation package error: {exc}") from exc
    if not wad and _doom_data(_archive_files()):
        ui.done("Doom's data is on the calculator already")
        store_doom({DOOM_APP: (JAILBREAK / package["doom"]["file"]).read_bytes()}, ui)
    else:
        store_doom(prepare_doom(package, wad, ui), ui)


def prepare_doom(package: dict, wad: str | None, ui: Progress) -> dict[str, bytes]:
    """Doom's archive files, from a WAD file or from the download."""
    try:
        if "doom" not in package:
            raise ValueError("it was built without Doom")
        app = (JAILBREAK / package["doom"]["file"]).read_bytes()
        mkwad = _load_mkwad()
    except Exception as exc:
        raise InstallError(f"Installation package error: {exc}") from exc
    if wad:
        try:
            data = Path(wad).read_bytes()
        except OSError as exc:
            raise InstallError(f"could not read WAD file: {exc}") from exc
    else:
        data = download_wad(ui)
        wad = "DOOM1.WAD"
    ui.begin("Converting the WAD file...")
    try:
        parts = mkwad.convert(data)
    except mkwad.WadError as exc:
        raise InstallError(f"could not convert {wad}: {exc}") from exc
    except (ValueError, IndexError, struct.error) as exc:
        raise InstallError(f"could not convert {wad}: the file is damaged") from exc
    ui.done(f"Converted {Path(wad).name} ({size_text(sum(map(len, parts)))})")
    # The app goes last: a launcher entry means that its data is complete.
    files = dict(zip(DOOM_FILES, parts))
    files[DOOM_APP] = app
    return files


def check_doom_names(files: dict[str, bytes], existing: dict[str, int]) -> None:
    for name in files:
        if name in existing and not _is_doom_file(name, existing[name]):
            raise InstallError(f"the calculator has a Python file named {name.upper()}. "
                               "Rename it first")


def store_doom(files: dict[str, bytes], ui: Progress) -> None:
    existing = _archive_files()
    check_doom_names(files, existing)
    # Without data in `files`, that on the calculator stays.
    ours = [name for name in ([DOOM_APP, *DOOM_FILES] if len(files) > 1 else [DOOM_APP])
            if name in existing and _is_doom_file(name, existing[name])]
    old = [name for name in ours if name not in files or
           not _same_file(name, files[name], existing)]
    store_files(files, ui, tuple(old))


def remove_doom(ui: Progress) -> None:
    existing = _archive_files()
    names = [name for name in [DOOM_APP, *DOOM_FILES, *DOOM_SAVES]
             if name in existing and _is_doom_file(name, existing[name])]
    if not names:
        raise InstallError("Doom is not installed")
    ui.begin("Removing Doom...")
    for name in names:
        delete_archive_name(_name_tokens(name))
    remaining = _archive_files()
    left = [name.upper() for name in names if name in remaining]
    if left:
        raise InstallError("could not delete " + ", ".join(left))
    ui.done("Removed Doom and its saved games")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Install rEVOluTIon or a single EVOKER app")
    parser.add_argument("--app", metavar="FILE",
                        help="install one .evapp file or app image without rebuilding EVOKER")
    parser.add_argument("--title", help="launcher title for an app image (default: file name)")
    parser.add_argument("--desc", help="launcher description for an app image")
    parser.add_argument("--icon", help="16x16 PNG icon for an app image")
    parser.add_argument("--name", help="app name on the calculator (default: from the file name)")
    parser.add_argument("--file", metavar="NAME=PATH", action="append", default=[],
                        help="store a data file for an app; .8xv AppVars work too; can be repeated")
    parser.add_argument("--doom", metavar="WAD", nargs="?", const="", default=None,
                        help="install only Doom; downloads the shareware DOOM1.WAD unless you give one")
    parser.add_argument("--remove-doom", action="store_true",
                        help="delete Doom, its data and its saved games")
    parser.add_argument("--game", metavar="ROM",
                        help="install a Game Boy game (.gb, .gbc or .zip); --title sets its name")
    parser.add_argument("--remove-game", metavar="ROM",
                        help="delete a game and its saves")
    parser.add_argument("--backup", metavar="FOLDER", nargs="?", const="", default=None,
                        help="copy saves, scores and settings to a new folder on the computer")
    parser.add_argument("--restore", metavar="FOLDER", help="put a backup back on the calculator")
    args = parser.parse_args(argv)
    if sum(map(bool, (args.app or args.file, args.doom is not None, args.remove_doom, args.game,
                      args.remove_game, args.backup is not None, args.restore))) > 1:
        parser.error("--doom, --remove-doom, --game, --remove-game, --backup and --restore "
                     "cannot be combined with other actions")
    try:
        init_usb_client()
    except Exception as exc:
        print(f"USB client unavailable: {exc}")
        return 1
    Color.init()
    interactive = interactive_session()
    if interactive:
        draw(page_header() + [
            "  Checking for TI-84 Evo...",
        ])
    else:
        print("rEVOluTIon - TI-84 Evo installer")
        print(f"Supported firmware: OS {', '.join(SUPPORTED_OS_VERSIONS)}\n")
    try:
        try:
            info = evo_usb.get_device_info()
        except RuntimeError:
            abort_transfer()
            info = evo_usb.get_device_info()
    except Exception:
        if interactive:
            show_cursor()
            print("  " + red("No TI-84 Evo found."))
            print("  Connect it with a USB-C data cable and try again.")
        else:
            print("No TI-84 Evo found. Connect it with a USB-C data cable and try again.")
        return 1
    pkg = str(info.get("pkg-version", "unknown"))
    if pkg not in SUPPORTED_OS_VERSIONS:
        supported = ", ".join(SUPPORTED_OS_VERSIONS)
        if interactive:
            show_cursor()
            draw(page_header("Unsupported firmware") + [
                f"  Found OS {pkg}.",
                f"  This installer needs OS {supported}.",
                "  No changes were made.",
            ])
        else:
            print(f"\nUnsupported firmware: detected OS {pkg}. "
                  f"This installer needs OS {supported}. No changes were made.")
        return 1
    global DEVICE_OS
    DEVICE_OS = pkg
    if not interactive:
        print(f"Detected OS {pkg}: supported.\n")
    saving = args.backup is not None or args.restore
    removing = args.remove_doom or args.remove_game
    if args.app or args.file or args.doom is not None or args.game or removing or saving:
        if interactive:
            hide_cursor()
            clear_screen()
            subtitle = "Removing Doom" if args.remove_doom else "Removing game" if removing \
                else "Restoring saves" if args.restore else "Backing up saves" if saving \
                else "Installing game" if args.game else "Installing app"
            sys.stdout.write("\n".join(page_header(subtitle) + [
                f"  Detected OS {pkg}: " + green("supported"),
                "",
            ]) + "\n")
            sys.stdout.flush()
        ui = Progress(interactive)
        try:
            if args.remove_doom:
                remove_doom(ui)
            elif args.doom is not None:
                install_doom(args.doom, ui)
            elif args.game:
                install_game(args.game, args.title, ui)
            elif args.remove_game:
                remove_game(args.remove_game, ui)
            elif args.restore:
                restore(args.restore, ui)
            elif saving:
                backup(args.backup, ui)
            if args.file:
                install_data_files(args.file, ui)
            if args.app:
                _need_new_evoker()
                install_app(args.app, args.title, args.desc, args.icon, args.name, ui)
        except KeyboardInterrupt:
            show_cursor()
            print("\nCancelled.")
            return 130
        except InstallError as exc:
            failed = "Failed: " if removing or saving else "Install failed: "
            if interactive:
                show_cursor()
                if ui.transient:
                    sys.stdout.write("\r\x1b[2K")
                sys.stdout.write("\n  " + red(failed) + str(exc) + "\n")
                sys.stdout.flush()
            else:
                print(failed + str(exc))
            return 1
        if removing or saving:
            show_cursor()
            return 0
        if interactive:
            show_cursor()
            draw(page_header("Installed") + [
                "  The app is saved in EVOKER's archive.",
                "",
                "  Open EVOKER from the HELP page of the home grid to see it.",
            ])
        else:
            print("Open EVOKER from the HELP page of the home grid to see it.")
        return 0

    try:
        package = evopack.load_package(JAILBREAK)
    except Exception as exc:
        print(f"Installation package error: {exc}")
        return 1

    if interactive:
        hide_cursor()
        try:
            if not warning_page(pkg):
                show_cursor()
                draw(page_header() + ["  Cancelled. No changes were made."])
                return 0
            selected = select_apps_tui(app_choices(package, _installed()))
            if selected is None:
                show_cursor()
                draw(page_header() + ["  Cancelled. No changes were made."])
                return 0
            if not confirm_tui(selected):
                show_cursor()
                draw(page_header() + ["  Cancelled. No changes were made."])
                return 0
            ui = Progress(True)
            clear_screen()
            sys.stdout.write("\n".join(page_header("Installing")) + "\n")
            sys.stdout.flush()
            try:
                install(package, selected, ui)
            except InstallError as exc:
                show_cursor()
                if ui.transient:
                    sys.stdout.write("\r\x1b[2K")
                sys.stdout.write("\n  " + red("Installation failed: ") + str(exc) + "\n")
                sys.stdout.write("  If the calculator is not back on the home grid, press 2nd, Mode, Enter.\n")
                sys.stdout.flush()
                return 1
            show_cursor()
            draw(page_header("Installed") + [
                "  EVOKER is installed for this session.",
                "",
                "  Open EVOKER from the HELP page of the home grid.",
                "  After a reboot, open the Python App, run EVOSETUP,",
                "  then open EVOKER from the HELP page again.",
                "",
                "  " + dim("Recovery: reboot to return to stock. If stuck, hold ALPHA + E + ENTER,"),
                "  " + dim("press ON while holding, then choose Reset, Erase Scratch only."),
            ])
            return 0
        except InstallError as exc:
            show_cursor()
            draw(page_header() + ["  " + red(str(exc)), "  No changes were made."])
            return 1
        except KeyboardInterrupt:
            show_cursor()
            print("\nCancelled.")
            return 130

    print(
        "\nThis uses an exploit to load EVOKER into RAM. EVOKER is kept in the archive\n"
        "so you can run EVOSETUP again after a reboot. It is not affiliated with\n"
        "Texas Instruments. Back up important files first. Use at your own risk."
    )
    accept = input('\nType "I AGREE" to continue: ').strip().lower()
    if accept != "i agree":
        print("Cancelled. No changes were made.")
        return 0
    try:
        selected = select_apps_cli(app_choices(package, _installed()))
    except InstallError as exc:
        print(f"\n{exc}")
        return 1
    titles = ", ".join(a["title"] for a in selected)
    confirm = input(f"\nInstall EVOKER with {len(selected)} app(s): {titles}? [Y/n]: ").strip().lower()
    if confirm not in ("", "y", "yes"):
        print("Cancelled. No changes were made.")
        return 0
    ui = Progress(False)
    try:
        install(package, selected, ui)
    except InstallError as exc:
        print(f"\nInstallation failed: {exc}")
        print("If the calculator is not back on the home grid, press 2nd, Mode, Enter.")
        return 1
    print(
        "\nDone! EVOKER is installed for this session.\n"
        "You can open EVOKER from the HELP page of the home grid.\n"
        "After a reboot, open the Python App and run EVOSETUP again."
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        print("\nCancelled.")
        raise SystemExit(130)
