# EVOKER SDK

SDK for building native Thumb-2 apps for EVOKER.

## Files

- `evo_api.h`: AppAPI function table
- `evo_lib.h`: drawing, text, icon, and framebuffer helpers
- `app.ld`: linker script for app blobs
- `build_app.sh`: build script
- `font_ce.bin` and `font_ce_spacing.bin`: font tables derived from GraphX (BSD-2-Clause; see `../THIRD_PARTY_NOTICES.md`)
- `template/app_template.c`: starter app

## Build an app

Requires an ARM GCC (`arm-linux-gnueabihf-gcc` or `arm-none-eabi-gcc`), `ld.lld`, and `llvm-objcopy`. Set `CC` to use a different compiler.

    cd api
    ./build_app.sh template/app_template.c myapp.bin

An app exports `app_main(AppAPI *api)` using the `EVO_ENTRY` macro. Avoid libc, floating point, and large stack arrays. Return when the user presses CLEAR. Call `api->present()` after drawing a frame. Save slots (`save_write`/`save_read`/`save_size`, 4 slots of up to 256 bytes) are backed by Protected Storage and persist across reboots automatically. API v5 adds `api->key_down(key)` for held-key checks; check `api_version >= 5` before using it.

To install that single app without rebuilding EVOKER:

    python3 ../installer/install.py --app myapp.bin --title "MY APP" --desc "Short description"

`--title` defaults to the filename, `--icon` takes 16 hex digits, and `--slot` picks an archive slot (`a`..`p`). App binaries up to 16 KiB can be installed this way. You can also pack a standalone `.evapp` file with `evoker/tools/pack_app.py` and pass it to `--app` without metadata flags.

See the comments in `evo_api.h` and `evo_lib.h` for available functions. Working examples are in `../apps`.

To include an app in the prebuilt EVOKER package, add it to `apps/apps.json` with `evoker/tools/new_app.py`, then run:

    python3 evoker/tools/build_all.py --apps myapp

Leave out `--apps` to include every app in the manifest.
