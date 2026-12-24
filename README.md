# rEVOluTIon

<img src="./web/images/rEVOluTIon.gif" width="480" alt="The rEVOluTIon logo on a glowing red and amber segmented LED display. Punched tape scrolls behind EVO and TI, showing the ARM Thumb instructions 2041, 2152, and 224D. A decimal point blinks 'ARM' in Morse code.">

> [!NOTE]
> I've been made aware that the broader TI calculator community is also working on a standardized jailbreak, toolchain, and emulator for the TI-84 Evo that will be released soon. Once that ecosystem is released, I'll link to it here as the recommended path for general development.

rEVOluTIon is a jailbreak and app launcher for the TI-84 Evo. It installs EVOKER, a custom home screen tile with ten apps, and includes tools for making your own.

Supported firmware: 
- 7.0.0.3996 (device confirmation)
- 7.1.0.4421 (device confirmation)
- 7.1.0.4404 (provisional, [emulator](https://github.com/Adamkadaban/evo-emulator/) confirmation)

## Install

**Back up anything important before you start. rEVOluTIon is not affiliated with Texas Instruments. Use at your own risk.**

1. Download the latest rEVOluTIon ZIP from the [Releases page](https://github.com/Adamkadaban/rEVOluTIon/releases/latest) and extract it.
2. Plug the TI-84 Evo into your computer with a USB-C data cable and turn it on. Leave it on the home grid (the screen with the app icons).
3. Install Python 3 from [python.org](https://www.python.org/downloads/). On Windows, check "Add Python to PATH" during setup.
4. Open a terminal in the extracted folder and run the installer:
   - Linux / macOS: `python3 installer/install.py`
   - Windows: `py installer\install.py`
5. Follow the on-screen prompts to choose your apps and install EVOKER.
6. Open EVOKER from the home grid.

After a reboot, open the Python App and run EVOSETUP to restore EVOKER.

If you prefer to build from source, clone the repository instead of downloading the release ZIP:

```bash
git clone https://github.com/Adamkadaban/rEVOluTIon.git
```

## Choose your apps

The installer lets you pick which of the ten built-in apps to install, including the DOOM NANO raycasting FPS port. To install a custom app without rebuilding EVOKER, see the [SDK guide](api/README.md).

Building from source requires an ARM C compiler (`arm-none-eabi-gcc`, `arm-linux-gnueabihf-gcc`, or Clang) and the LLVM tools `ld.lld` (or GNU ARM `ld`), `llvm-objcopy`, `llvm-objdump`, and `llvm-nm` in your `PATH`. On Windows, install the Arm GNU Toolchain and LLVM, then add their `bin` folders to `PATH`.

Build a package in `jailbreak/` with the apps you want:

```bash
python3 evoker/tools/build_all.py --apps snake,pong
```

On Windows, use `py evoker\tools\build_all.py --apps snake,pong`. Leave out `--apps` to build every app in the manifest.

App images follow the CE toolchain scale: up to 64 KiB initialized image plus a separate 60 KiB BSS/heap region, with the loader relocating word fixups at launch. The SDK includes a C runtime (`main`, malloc, string/memory, ctype, stdlib, printf and a text console), CE-style compatibility layers (`keypadc`, RGB565 GraphX sprites/drawing, math/time, ZX7 decompression, minimal C++ headers), a convimg-lite asset converter, and a CE-style `Makefile` project layer; see the [SDK guide](api/README.md), `examples/hello`, and `examples/legacy` to make your own app.

## Dump readable flash

To dump the readable OS/app and platform flash regions over USB:

```bash
python3 installer/dump_flash.py --output-dir evo-flash-dump
```

Leave the calculator on the home grid. If EVOKER is installed, this opens Python File Manager and consumes the archived PY2RAM/EVOSETUP staging; rerun EVOSETUP afterward.

## Recovery

Rebooting returns the calculator to stock. If it gets stuck, turn it off, hold ALPHA + E + ENTER, and press ON while holding all three. In the Engineering menu, go to Reset and select only Erase Scratch. Do not select Erase OS and Apps or Reset Archive.

## License

rEVOluTIon is released under the GNU GPL v3. See [LICENSE](LICENSE). Third-party credits and licenses are in `THIRD_PARTY_NOTICES.md`.
