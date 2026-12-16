# Evoker source

Evoker is the native launcher and runtime used by rEVOluTIon.

- `launcher/launcher.c`: EVOKER app list, About and Uninstall screens.
- `sdk/runtime.S`, `runtime_extra.S`, `persistence.S`: runtime entry, AppAPI
  wrappers, drawing helpers, snapshot and persistence support.
- `proto/icon_n.bin`, `proto/icon_s.bin`: normal and selected home tile icons.
- `tools/build_all.py`: builds the launcher, bundled apps, resident image,
  MicroPython payload modules, and generated installer into `jailbreak/`.
- `tools/new_app.py`: scaffolds a new app under `apps/<name>/<name>.c`.
- `tools/stub.c`: fallback used when a manifest source file is missing.

The SDK headers, font tables, linker script, and standalone app build script are
in `api/`. Bundled apps are in `apps/`. `apps/apps.json` is the source manifest
for app order, titles, descriptions, and icons.

## Rebuild

Requires `arm-linux-gnueabihf-gcc`, `ld.lld`, `llvm-objcopy`, `llvm-mc`,
`llvm-readelf`, `llvm-objdump`, `llvm-nm`, and `mpy-cross` in `PATH` (or set
`MPY_CROSS` to its path).

    cd /path/to/rEVOluTIon
    python3 evoker/tools/build_all.py

Build intermediates are written to `evoker/build/`. The files needed by the
installer are copied to `jailbreak/`. `jailbreak/README.md` explains the
generated `8xpy2` files.
