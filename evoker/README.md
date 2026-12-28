# Evoker source

Evoker is the native launcher and runtime used by rEVOluTIon.

- `launcher/launcher.c`: EVOKER's app list, file manager, and settings. Settings
  are stored in `EVOKERCF`. `SHOTS=dir sh tests/launcher/run.sh` tests it and
  saves screenshots.
- `sdk/runtime.S`, `runtime_extra.S`, `persistence.S`, `save_ps.S`,
  `key_down.S`: runtime entry, AppAPI wrappers, drawing helpers, archive
  persistence, Protected Storage save slots, and held-key checks.
- `sdk/app_loader.c`: finds and runs apps in place from the archive, and
  implements the AppAPI archive file functions. When an app exits, it adds new
  files to the OS's list of variables, so that computers see them.
- `sdk/resolver.S`: firmware profile selection and OS/board call trampolines.
- `tools/profiles.py`: per-firmware binding profiles shared by the resident
  and installer tooling.
- `proto/icon_n.bin`, `proto/icon_s.bin`: normal and selected home tile icons.
  `proto/app.png` is the default icon for apps without one.
- `tools/icons.py`: reads app icons.
- `tools/build_all.py`: builds the launcher, selected apps, resident core,
  and installer package into `jailbreak/`.
- `tools/evopack.py`: composes the resident image from the prebuilt core, builds
  the installer payload, and packs apps into `.evapp` files.
- `tools/evimg.py`: app image checker and ELF conversion.
- `tools/build_app.py`: compiles and links apps. `api/project.py` uses it too.
- `tools/new_app.py`: scaffolds a new app under `apps/<name>/<name>.c`.
- `tools/pack_app.py`: packs a compiled app into one `.evapp` file for single-app install.
- `tools/convimg.py`, `tools/zx7.py`: convimg-lite asset converter (PNG to
  CE-style 8bpp sprites/1555 palettes) and ZX7 encoder/decoder used by tooling
  and tests.

The SDK headers, font tables, linker script, standalone app build script, and
CE-style compatibility layers (`keypadc`, RGB565 `graphx`, `math`, `time`,
`compression`, minimal C++ headers) are in `api/`. Bundled apps are in `apps/`. `apps/apps.json` is the source manifest
for app order, titles, descriptions, and the start of the names of their data files (`files`). Icons are `apps/<name>/icon.png`. Doom (`apps/doom`) is a separate
Makefile project, because it needs a WAD file to install.

## Rebuild

Requires an ARM GCC supporting Cortex-M33 (`arm-linux-gnueabihf-gcc` or
`arm-none-eabi-gcc`) plus `ld.lld`, `llvm-objcopy`, `llvm-objdump`, and `llvm-nm`
in `PATH`. Set `CC` to override the compiler. `mpy-cross` is not needed; data
modules are emitted in Python. Apps alone need only the compiler; see
`api/README.md`.

    cd /path/to/rEVOluTIon
    python3 evoker/tools/build_all.py
    python3 evoker/tools/build_all.py --apps snake,pong

On Windows, install the Arm GNU Toolchain (`arm-none-eabi-gcc`) and LLVM,
add both `bin` directories to `PATH`, then run from the repository root:

    py evoker\tools\build_all.py
    py evoker\tools\build_all.py --apps snake,pong

With `--apps`, only the selected apps are compiled and written to the
`jailbreak/` package, along with Doom. Build intermediates are written to `evoker/build/`.
`jailbreak/README.md` explains the package files.
