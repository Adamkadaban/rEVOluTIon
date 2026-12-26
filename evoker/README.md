# Evoker source

Evoker is the native launcher and runtime used by rEVOluTIon.

- `launcher/launcher.c`: EVOKER app list, About and Uninstall screens.
- `sdk/runtime.S`, `runtime_extra.S`, `persistence.S`, `dynamic.S`, `save_ps.S`,
  `key_down.S`: runtime entry, AppAPI wrappers, drawing helpers, archive
  persistence, installable archive apps, Protected Storage save slots, and
  held-key checks. On every supported OS the installer ships a core-only
  resident and the app loader lazily allocates the 124 KiB scratch block from
  the firmware heap on first app launch.
- `sdk/resolver.S`: firmware profile selection and OS/board call trampolines.
- `tools/profiles.py`: per-firmware binding profiles shared by the resident
  and installer tooling.
- `proto/icon_n.bin`, `proto/icon_s.bin`: normal and selected home tile icons.
- `tools/build_all.py`: builds the launcher, selected apps, resident core,
  and installer package into `jailbreak/`.
- `tools/evopack.py`: composes a resident image for the selected apps from
  the prebuilt core and app artifacts, and builds the installer payload. Apps
  are EV2I images embedded as built-ins or wrapped in EVAP v2 archive packages.
- `tools/evimg.py`: EV2I container parser/builder and ELF relocation extraction.
- `tools/build_app.py`: compiles an app source into EV2I with the linker script.
- `tools/new_app.py`: scaffolds a new app under `apps/<name>/<name>.c`.
- `tools/pack_app.py`: packs a compiled app into one `.evapp` file for single-app install.
- `tools/convimg.py`, `tools/zx7.py`: convimg-lite asset converter (PNG to
  CE-style 8bpp sprites/1555 palettes) and ZX7 encoder/decoder used by tooling
  and tests.

The SDK headers, font tables, linker script, standalone app build script, and
CE-style compatibility layers (`keypadc`, RGB565 `graphx`, `math`, `time`,
`compression`, minimal C++ headers) are in `api/`. Bundled apps are in `apps/`. `apps/apps.json` is the source manifest
for app order, titles, descriptions, and icons.

## Rebuild

Requires an ARM GCC supporting Cortex-M33 (`arm-linux-gnueabihf-gcc` or
`arm-none-eabi-gcc`, or Clang) plus `ld.lld` (or GNU ARM `ld`), `llvm-objcopy`,
`llvm-objdump`, and `llvm-nm` in `PATH`. Set `CC` to override the compiler.
Apps are linked as relocatable EV2I images: up to 64 KiB initialized image plus
a separate 60 KiB BSS/heap region at image offset 0x10000, loaded into a 124 KiB
resident scratch area with word relocation fixups applied at launch. `mpy-cross`
is not needed; data modules are emitted in Python.

    cd /path/to/rEVOluTIon
    python3 evoker/tools/build_all.py
    python3 evoker/tools/build_all.py --apps snake,pong

On Windows, install the Arm GNU Toolchain (`arm-none-eabi-gcc`) and LLVM,
add both `bin` directories to `PATH`, then run from the repository root:

    py evoker\tools\build_all.py
    py evoker\tools\build_all.py --apps snake,pong

With `--apps`, only the selected apps are compiled and written to the
`jailbreak/` package. Build intermediates are written to `evoker/build/`.
`jailbreak/README.md` explains the package files.
