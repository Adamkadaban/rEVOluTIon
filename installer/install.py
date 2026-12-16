#!/usr/bin/env python3
"""rEVOluTIon installer for TI-84 Evo (OS 7.0.0.3996)."""
from __future__ import annotations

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


try:
    if platform.system() == "Windows":
        load_pyserial()
    evo_usb = load_evo_usb()
except Exception as exc:
    print(f"USB client unavailable: {exc}")
    raise SystemExit(1)

JAILBREAK = ROOT / "jailbreak"
APPS = json.loads((ROOT / "apps" / "apps.json").read_text())
SUPPORTED_OS = "7.0.0.3996"
MASK_RE = re.compile(r"write32\s*\(\s*base\s*\+\s*(\d+)\s*,\s*0x[0-9A-Fa-f]+\s*\)\s*# RVO_MASK")


def load_payload():
    modules = sorted(p.stem for p in JAILBREAK.glob("evo*.8xpy2"))
    if not modules:
        raise InstallError("installer payload files are missing from jailbreak/")
    source = (JAILBREAK / "installtile.py").read_text()
    match = MASK_RE.search(source)
    if not match:
        raise InstallError("installer payload has no app-selection hook")
    return modules, int(match.group(1)), source

KEY = {
    "clear": 15,
    "f5": 49,
}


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
                "  " + bold("Found TI-84 Evo") + "  " + dim("OS " + os_version),
                "",
                "  This uses an exploit to load EVOKER into RAM and save it in a",
                "  snapshot. It is not affiliated with Texas Instruments.",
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
            if key in ("q", "escape"):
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
            if key in ("q", "escape"):
                return None, None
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
                    mask = 0
                    selected = []
                    for i, app in enumerate(apps):
                        if chosen[i]:
                            mask |= 1 << i
                            selected.append(app)
                    return mask, selected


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
            if key in ("q", "escape"):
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


def press(usb, key: str, delay: float = 0.35) -> None:
    usb.send_scancode(KEY[key])
    time.sleep(delay)


def stage_appvar(path: Path) -> None:
    raw = path.read_bytes()
    if len(raw) < 3:
        raise InstallError(f"installer payload is truncated: {path.name}")
    body, checksum = raw[:-2], int.from_bytes(raw[-2:], "big")
    if evo_usb.evo_checksum(body) != checksum:
        raise InstallError(f"installer payload checksum failed: {path.name}")
    outer = evo_usb.cbor_loads(body)
    if not isinstance(outer, dict) or outer.get("metaData", {}).get("type") != 15:
        raise InstallError(f"unexpected installer payload: {path.name}")
    name = path.stem
    url = (
        "hh01/xfr/var?name=" + evo_usb.url_encode_name(name)
        + "&type=15&memtarget=0&policy=1"
    )
    evo_usb._put_request(url, body)


def stage_script(name: str, source: str) -> None:
    payload = evo_usb.build_payload(name, source)
    url = (
        "hh01/xfr/var?name=" + evo_usb.url_encode_name(name)
        + "&type=15&memtarget=0&policy=1"
    )
    evo_usb._put_request(url, payload)


def delete_direct(name: str, type_id: int = 15) -> None:
    try:
        url = f"hh01/del/var?name={evo_usb.url_encode_name(name)}&type={type_id}"
        evo_usb._put_request(url, b"\x00")
    except Exception:
        pass


def select_apps_cli():
    apps = APPS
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
    mask = 0
    selected = []
    for i, app in enumerate(apps):
        if chosen[i]:
            mask |= 1 << i
            selected.append(app)
    return mask, selected


def install(mask: int, modules: list[str], mask_off: int, source: str, ui: Progress) -> None:
    script_name = "evosetup"
    try:
        ui.ask("Make sure the calculator is awake and on the home grid. Press Enter here when ready.")
        ui.begin("Uploading installer...")
        for mod in modules:
            delete_direct(mod)
        delete_direct(script_name)
        for mod in modules:
            stage_appvar(JAILBREAK / f"{mod}.8xpy2")

        selected_source = MASK_RE.sub(
            f"write32(base + {mask_off}, 0x{mask:08X})  # RVO_MASK",
            source,
        )
        stage_script(script_name, selected_source)
        ui.done("Uploaded installer")

        ui.ask("On the calculator, run EVOSETUP from Python. Press Enter here when it has finished and you are back on the home grid.")
        ui.done("EVOKER installer finished")

        ui.ask("On the calculator's homescreen, open the EVOKER app. If EVOKER is not there, stop and rerun the installer. Press Enter here after EVOKER is open.")
        ui.begin("Saving the boot snapshot...")
        press(evo_usb, "clear", 8.0)
        ui.done("Saved the boot snapshot")

        ui.begin("Cleaning up temporary files...")
        for mod in modules:
            delete_direct(mod)
        delete_direct(script_name)
        ui.done("Cleaned up temporary files")

        ui.ask("On the calculator, open EVOKER again. Press Enter here after EVOKER is open.")
        ui.begin("Refreshing the saved snapshot...")
        press(evo_usb, "f5", 16.0)
        ui.done("Refreshed the saved snapshot")
    except InstallError:
        raise
    except Exception as exc:
        raise InstallError(f"USB communication failed: {exc}") from exc

def main() -> int:
    Color.init()
    interactive = interactive_session()
    if interactive:
        draw(page_header() + [
            "  Checking for TI-84 Evo...",
        ])
    else:
        print("rEVOluTIon - TI-84 Evo installer")
        print(f"Supported firmware: OS {SUPPORTED_OS}\n")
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
    if pkg != SUPPORTED_OS:
        if interactive:
            show_cursor()
            draw(page_header("Unsupported firmware") + [
                f"  Found OS {pkg}.",
                f"  This installer needs OS {SUPPORTED_OS}.",
                "  No changes were made.",
            ])
        else:
            if pkg.startswith("7.1"):
                print("\nOS 7.1 is not supported by this release yet. No changes were made.")
            else:
                print(f"\nUnsupported firmware. This installer needs OS {SUPPORTED_OS}. No changes were made.")
        return 1
    if not APPS:
        print("No apps are listed in apps/apps.json.")
        return 1
    try:
        modules, mask_off, source = load_payload()
    except InstallError as exc:
        print(f"Installation payload error: {exc}")
        return 1

    if interactive:
        hide_cursor()
        try:
            if not warning_page(pkg):
                show_cursor()
                draw(page_header() + ["  Cancelled. No changes were made."])
                return 0
            mask, selected = select_apps_tui(APPS)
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
                install(mask, modules, mask_off, source, ui)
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
                "  EVOKER is installed and the boot snapshot is saved.",
                "",
                "  Open EVOKER from the HELP page of the home grid.",
                "  If the calculator ends on another screen after the refresh, press the Home key (ON).",
                "",
                "  " + dim("Recovery: turn off, hold ALPHA + E + ENTER, press ON while holding,"),
                "  " + dim("then choose Reset, Erase Scratch only."),
            ])
            return 0
        except KeyboardInterrupt:
            show_cursor()
            print("\nCancelled.")
            return 130

    print(
        "\nThis uses an exploit to load EVOKER into RAM and save it in a snapshot.\n"
        "It is not affiliated with Texas Instruments. Back up important files first.\n"
        "Use at your own risk."
    )
    accept = input('\nType "I AGREE" to continue: ').strip().lower()
    if accept != "i agree":
        print("Cancelled. No changes were made.")
        return 0
    mask, selected = select_apps_cli()
    titles = ", ".join(a["title"] for a in selected)
    confirm = input(f"\nInstall EVOKER with {len(selected)} app(s): {titles}? [Y/n]: ").strip().lower()
    if confirm not in ("", "y", "yes"):
        print("Cancelled. No changes were made.")
        return 0
    ui = Progress(False)
    try:
        install(mask, modules, mask_off, source, ui)
    except InstallError as exc:
        print(f"\nInstallation failed: {exc}")
        print("If the calculator is not back on the home grid, press 2nd, Mode, Enter.")
        return 1
    print(
        "\nDone! EVOKER is installed and the boot snapshot is saved.\n"
        "You can open EVOKER from the HELP page of the home grid.\n"
        "If the calculator is not back on the home grid, press 2nd, Mode, Enter."
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        print("\nCancelled.")
        raise SystemExit(130)
