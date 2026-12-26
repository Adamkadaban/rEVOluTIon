# Installer package

These files are generated from the Evoker source by
`evoker/tools/build_all.py`. They are not hand-edited.

The installer composes a resident image for the selected apps from these
prebuilt artifacts. Selecting a subset does not include unselected app code,
and the installing machine does not need a compiler or `mpy-cross`.

- `package.json`: package format, target OS, core and asset hashes, and app
  metadata.
- `core.bin`: fixed-size resident core (runtime, launcher, layout header
  placeholder, catalog area, and persistence block).
- `apps/*.bin`: compiled app binaries present in this package.
- `assets/`: tile icons and the font spacing table.
- `alloc_payload.bin`: stage-1 allocator template. The installer patches its
  allocation size for each composed core-only resident; the loader allocates
  the 124 KiB app scratch block lazily on first launch.

Rebuild all manifest apps:

    python3 evoker/tools/build_all.py

Build only selected apps:

    python3 evoker/tools/build_all.py --apps snake,pong
