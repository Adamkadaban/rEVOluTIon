#!/usr/bin/env python3
"""rEVOluTIon installer for TI-84 Evo (OS 7.0.0.3996, 7.1.0.4421, 7.1.0.4404)."""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import io
import json
import os
import platform
import re
import shutil
import sys
import tarfile
import tempfile
import time
import urllib.request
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

EVO_CHUNK_NAMES = [f"evo{chr(ord('a') + i)}" for i in range(26)]

# Little-endian 16-bit Evo name tokens for "PY2RAM" ('2' is 0xE403, outside a..z).
PY2RAM_TOKENS = bytes.fromhex("0fe818e803e411e800e80ce8")


def _name_tokens(name: str) -> bytes:
    """Encode an ASCII letter name as little-endian Evo tokens (a..z -> 0xE800..0xE819)."""
    out = bytearray()
    for c in name.lower():
        if not ("a" <= c <= "z"):
            raise ValueError(f"unsupported archive name: {name}")
        out += bytes([ord(c) - ord("a"), 0xE8])
    return bytes(out)


def _archive_url(name_tokens: bytes, action: str = "xfr", type_id: int = 15) -> str:
    """Build a USB transfer/delete URL for an archived variable (memtarget=1, policy=1 overwrite)."""
    enc = evo_usb.url_encode_name_bytes(name_tokens + b"\x00\x00")
    if action == "del":
        return f"hh01/del/var?name={enc}&type={type_id}"
    return f"hh01/xfr/var?name={enc}&type={type_id}&memtarget=1&policy=1"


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
    body += evo_usb.cbor_text("size") + evo_usb.cbor_uint(len(data))
    body += evo_usb.cbor_text("data") + evo_usb.cbor_bytes(data)
    body += b"\xff"
    checksum = evo_usb.evo_checksum(body)
    return body + bytes([checksum >> 8, checksum & 0xFF])


def _source_container(name: str, source: str, tokens: bytes | None = None) -> bytes:
    appvar = evo_usb.build_appvar(name.upper(), source)
    if tokens is None:
        tokens = _name_tokens(name)
    return _binary_container(appvar, tokens)


def store_archive_container(name_tokens: bytes, container: bytes, type_id: int = 15) -> None:
    evo_usb._put_request(_archive_url(name_tokens, "xfr", type_id), container)


def delete_archive_name(name_tokens: bytes, type_id: int = 15) -> None:
    try:
        evo_usb._put_request(_archive_url(name_tokens, "del", type_id), b"\x00")
    except Exception:
        pass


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


def select_apps_tui(apps):
    chosen = [True] * len(apps)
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

    def ask(self, message):
        show_cursor()
        if self.tty:
            if self.transient:
                sys.stdout.write("\r\x1b[2K")
            sys.stdout.write("  " + cyan("?") + "  " + message + "\n")
            sys.stdout.write("  Press Enter when done: ")
            sys.stdout.flush()
        else:
            print(message, flush=True)
            sys.stdout.write("Press Enter when done: ")
            sys.stdout.flush()
        try:
            input()
        except EOFError as exc:
            raise InstallError("input ended while waiting for confirmation") from exc
        if self.tty:
            hide_cursor()


def select_apps_cli(apps):
    chosen = [True] * len(apps)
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


def install(package: dict, selected: list[dict], ui: Progress) -> None:
    script_name = "evosetup"
    target_os = DEVICE_OS or SUPPORTED_OS
    try:
        selected_ids = [a["id"] for a in selected]
        resident_ids, archive_ids = evopack.partition_apps(package, selected_ids)
        resident, modules, source = evopack.build_install_payload(
            JAILBREAK, package, resident_ids,
            os_version=target_os,
        )
        module_type = evopack.profiles.module_type_for_os(target_os)
    except Exception as exc:
        raise InstallError(f"Could not prepare installer payload: {exc}") from exc
    try:
        ui.begin("Storing EVOKER in archive...")
        for name in EVO_CHUNK_NAMES:
            delete_archive_name(_name_tokens(name), module_type)
            if module_type != 15:
                delete_archive_name(_name_tokens(name), 15)
        delete_archive_name(_name_tokens(script_name))
        delete_archive_name(PY2RAM_TOKENS)
        for mod, raw in modules:
            tokens = _name_tokens(mod)
            if module_type == 18:
                # 7.1 MPY modules (wire type 18) carry their name in the CBOR
                # metadata; the named-URL transfer path only supports type 15.
                evo_usb._put_request("hh01/xfr/var?memtarget=1&policy=1", raw)
            else:
                store_archive_container(tokens, raw, module_type)
        store_archive_container(
            _name_tokens(script_name),
            _source_container(script_name, source),
        )
        # PY2RAM tells the Python File Manager which archived scripts/modules to
        # copy into RAM on open (it consumes PY2RAM; post_install recreates it).
        py2ram_source = "".join(
            f"#{name}\r\n" for name in [script_name.upper()] + [m.upper() for m, _ in modules]
        )
        store_archive_container(
            PY2RAM_TOKENS,
            _source_container("PY2RAM", py2ram_source, PY2RAM_TOKENS),
        )
        ui.done(f"Stored EVOKER and {len(modules)} data module(s) in archive")
        managed_archive = list(package.get("archive_apps", []))
        for idx in range(len(managed_archive)):
            delete_archive_name(_name_tokens(evopack.APP_SLOTS[idx]))
        for app_id in archive_ids:
            app = next(a for a in package["apps"] if a["id"] == app_id)
            slot = evopack.APP_SLOTS[managed_archive.index(app_id)]
            install_app(
                str(JAILBREAK / app["file"]), app["title"], app["desc"],
                app.get("icon"), slot, ui,
            )

        ui.ask(
            "On the calculator, open the Python App, select EVOSETUP, "
            "and press Enter to run it. Press Enter here once it finishes and "
            "you are back on the home grid."
        )
        ui.done("EVOKER installer finished")
    except InstallError:
        raise
    except Exception as exc:
        raise InstallError(f"USB communication failed: {exc}") from exc


def _existing_app_slots() -> set[str]:
    try:
        entries = evo_usb.list_files()
    except Exception as exc:
        raise InstallError(f"could not read calculator directory: {exc}") from exc
    return {
        str(entry.get("name", "")).lower()
        for entry in entries
        if entry.get("type") == 15
    }


def _reserved_archive_slots() -> set[str]:
    try:
        package = evopack.load_package(JAILBREAK)
    except Exception:
        return set(evopack.APP_SLOTS[:5])
    return set(evopack.APP_SLOTS[:len(package.get("archive_apps", []))])


def _pick_app_slot(slot: str | None, existing: set[str] | None = None,
                   reserved: set[str] | None = None) -> str:
    slots = evopack.APP_SLOTS
    if slot:
        name = slot.lower()
        if len(name) == 1 and "a" <= name <= "p":
            name = "evp" + name
        if name not in slots:
            raise InstallError("--slot must be one of evpa..evpp (or letter a-p)")
        return name
    if existing is None:
        existing = _existing_app_slots()
    reserved = reserved or set()
    for name in reversed(slots):
        if name not in existing and name not in reserved:
            return name
    raise InstallError("all free EVOKER app slots are full; choose a slot with --slot")


def install_app(app_file: str, title: str | None, desc: str | None,
                icon: str | None, slot: str | None, ui: Progress) -> None:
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
    name = _pick_app_slot(slot, None if slot else _existing_app_slots(),
                         _reserved_archive_slots())
    label = data[12:28].split(b"\0", 1)[0].decode("ascii", "replace")
    tokens = _name_tokens(name)
    try:
        ui.begin(f"Installing {label} in archive slot {name}...")
        delete_archive_name(tokens)
        store_archive_container(tokens, _binary_container(data, tokens))
        ui.done(f"Installed {label} ({len(data)} bytes)")
    except InstallError:
        raise
    except Exception as exc:
        raise InstallError(f"USB communication failed: {exc}") from exc


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Install rEVOluTIon or a single EVOKER app")
    parser.add_argument("--app", metavar="FILE",
                        help="install one app binary or .evapp file without rebuilding EVOKER")
    parser.add_argument("--title", help="launcher title for a raw app binary (default: filename)")
    parser.add_argument("--desc", help="launcher description for a raw app binary")
    parser.add_argument("--icon", help="8x8 icon as 16 hex digits for a raw app binary")
    parser.add_argument("--slot", help="archive app slot a-p (default: first free)")
    args = parser.parse_args(argv)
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
    if args.app:
        if interactive:
            hide_cursor()
            clear_screen()
            sys.stdout.write("\n".join(page_header("Installing app") + [
                f"  Detected OS {pkg}: " + green("supported"),
                "",
            ]) + "\n")
            sys.stdout.flush()
        ui = Progress(interactive)
        try:
            install_app(args.app, args.title, args.desc, args.icon, args.slot, ui)
        except InstallError as exc:
            if interactive:
                show_cursor()
                if ui.transient:
                    sys.stdout.write("\r\x1b[2K")
                sys.stdout.write("\n  " + red("Install failed: ") + str(exc) + "\n")
                sys.stdout.flush()
            else:
                print(f"Install failed: {exc}")
            return 1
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
            selected = select_apps_tui(package["apps"])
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
    selected = select_apps_cli(package["apps"])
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
