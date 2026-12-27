# Installer package

These files are generated from the Evoker source by
`evoker/tools/build_all.py`. They are not hand-edited.

The installer stores the resident image and the selected apps as archive files.
The installing machine does not need a compiler or `mpy-cross`.

- `package.json`: package format, target OS, core and asset hashes, and app
  metadata.
- `core.bin`: fixed-size resident core (runtime, launcher, app loader, layout
  header placeholder, app list, and persistence block).
- `apps/*.evapp`: compiled apps, the same files that `make` builds for any app.
- `apps/doom.evapp`: the Doom engine without game data, for
  `installer/install.py --doom`. See `apps/doom/README.md`.
- `assets/`: tile icons and the font spacing table.
- `alloc_payload.bin`: stage-1 allocator template. The installer patches in the
  size of the resident.

Rebuild all manifest apps:

    python3 evoker/tools/build_all.py

Build only selected apps:

    python3 evoker/tools/build_all.py --apps snake,pong
