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

Requires `arm-linux-gnueabihf-gcc`, `ld.lld`, and `llvm-objcopy`.

    cd api
    ./build_app.sh template/app_template.c myapp.bin

An app exports `app_main(AppAPI *api)` using the `EVO_ENTRY` macro. Avoid libc, floating point, and large stack arrays. Return when the user presses CLEAR. Call `api->present()` after drawing a frame. API v5 adds `api->key_down(key)` for held-key checks; check `api_version >= 5` before using it.

See the comments in `evo_api.h` and `evo_lib.h` for available functions. Working examples are in `../apps`.
