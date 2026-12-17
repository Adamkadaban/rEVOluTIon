# Evoker source

Evoker is the native launcher and runtime used by rEVOluTIon.

- `launcher/launcher.c`: EVOKER app list, About and Uninstall screens.
- `sdk/runtime.S`, `runtime_extra.S`, `persistence.S`, `dynamic.S`, `save_ps.S`,
  `key_down.S`: runtime entry, AppAPI wrappers, drawing helpers, archive
  persistence, installable archive apps, Protected Storage save slots, and
  held-key checks.
- `sdk/resolver.S`: firmware profile selection and OS/board call trampolines.
- `tools/profiles.py`: per-firmware binding profiles shared by the resident
  and installer tooling.
- `proto/icon_n.bin`, `proto/icon_s.bin`: normal and selected home tile icons.
- `tools/build_all.py`: builds the launcher, selected apps, resident core,
  and installer package into `jailbreak/`.
- `tools/evopack.py`: composes a resident image for the selected apps from
  the prebuilt core and app artifacts, and builds the installer payload.
- `tools/new_app.py`: scaffolds a new app under `apps/<name>/<name>.c`.
- `tools/pack_app.py`: packs a compiled app into one `.evapp` file for single-app install.

The SDK headers, font tables, linker script, and standalone app build script are
in `api/`. Bundled apps are in `apps/`. `apps/apps.json` is the source manifest
for app order, titles, descriptions, and icons.

## Rebuild

Requires an ARM GCC supporting Cortex-M33 (`arm-linux-gnueabihf-gcc` or
`arm-none-eabi-gcc`) plus `ld.lld`, `llvm-objcopy`, `llvm-objdump`, and
`llvm-nm` in `PATH`. Set `CC` to override the compiler. `mpy-cross` is not
needed; payload modules are emitted in Python.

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
