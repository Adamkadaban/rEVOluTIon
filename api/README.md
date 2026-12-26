# EVOKER SDK

SDK for building native Thumb-2 apps for EVOKER using a CE-style C runtime.

## Toolchain model

- Apps are linked at address 0 with one initialized image and a separate BSS.
- Scale (matching the CE toolchain): up to **64 KiB** initialized image, a
  separate **60 KiB** BSS/heap region at image offset 0x10000, and about 4 KiB
  of stack budget. One running app gets a 0x1F000 (124 KiB) scratch region.
- The installer ships only the core resident on every supported OS, and the
  loader asks the firmware allocator for the scratch block on the first app
  launch (CE/Artifice-style dynamic RAM reuse). Keeping the 124 KiB region out
  of the resident leaves enough contiguous RAM for the Python installer on both
  7.0 and 7.1 while preserving the same per-app image/BSS limits.
- App images use the self-describing `EV2I` container (`evoker/tools/evimg.py`):
  image bytes, entry offset, BSS size, and a sorted table of 32-bit word fixup
  offsets. The loader copies the image to resident scratch, zeroes BSS, and adds
  the load base to each listed word (code literal pools, `.data`, pointer
  tables, `.init_array` entries). Legacy EVAP v1 raw apps and raw built-in apps
  still load.
- Archive-installed apps use EVAP v2: `EVAP` + version 2 + payload length +
  72-byte catalog entry + one complete EV2I container.
- Builds need an ARM compiler (`arm-none-eabi-gcc`,
  `arm-linux-gnueabihf-gcc`, or Clang), and `ld.lld` or GNU ARM `ld`.
  Compiler-generated relocations are limited to word fixups: compile with
  `-fno-pic -fno-pie` plus `-mword-relocations` (GCC) or `-mno-movt` (Clang).

## Files

- `evo_api.h`: AppAPI v5 function table
- `evo_lib.h`: drawing, text, icon, and framebuffer helpers
- Standard headers added for calculator apps: `inttypes.h`, `stdbit.h`
  (C23 bit utilities), `stdckdint.h`, `byteswap.h`, `alloca.h`, plus extended
  `string.h`, `stdlib.h`, and `stdio.h` (`asprintf`, `perror`)
- `app.ld`: linker script (image at 0, BSS at 0x10000, heap end 0x1F000)
- `crt0.S`, `include/`, `libc/`: C runtime for hosted-style `int main(void)` apps
  (string/memory plus CE-style extensions such as `memccpy`, `memmem`,
  `memrchr`, `stpcpy`, `strcasestr`, `strsep`; ctype; stdlib with
  `strtol`/`strtoll`/`strtoul`/`strtoull`, `lldiv`, `qsort`, `bsearch`, and a
  first-fit `malloc`/`calloc`/`realloc`/`free` heap over the loader region;
  `printf`/`snprintf`/`asprintf` on nanoprintf; `perror`; a 40x24 text
  console; `exit`/`atexit`/`at_quick_exit`/`quick_exit`/C++ destructor
  handling).
- CE-style compatibility layers:
  - `keypadc.h`: `kb_Scan`, `kb_ScanGroup`, `kb_AnyKey`, `kb_Data`,
    `kb_IsDown`, key constants, and scanning modes backed by `api->key_down`.
    CE keypad interrupts and the ON key are not available on Evo.
  - `graphx.h`: RGB565 implementation of the common GraphX API using the
    AppAPI 320x240 RGB565 surface. Sprites are CE 8bpp indexed `gfx_sprite_t`
    images with 1555 palettes and transparency, conversion, sprites, scaled
    sprites, tiles, clipping, primitives, and text. There is no full 8bpp
    indexed framebuffer (it would exceed the 60 KiB BSS/heap region) and
    some advanced GraphX features such as RLET and full custom fonts are not
    implemented.
  - `math.h`: compact single-precision `libm` with `double` wrappers
    (`sqrt`, trig, inverse trig, `exp`, `log`, `pow`, rounding, `ldexp`,
    `frexp`; double wrappers mostly compute at float precision).
  - `time.h`: `clock()` in milliseconds from `api->ticks()`, `time()` anchored
    to the RTC hour/minute (no date), and `difftime()`.
  - `compression.h`: bounds-checked ZX7 decoder `evo_zx7_decompress()` and the
    CE-compatible `zx7_Decompress()` entry point.
  - `include/c++/`: minimal freestanding C++ headers (`new`, `cstdint`,
    `cstddef`, `cstdio`, `cstdlib`, `cstring`, `cctype`, `climits`, `cassert`,
    `ctime`, `cmath`, `utility`, `algorithm`) with placement/nothrow new and
    `std::` helpers; there are no STL containers or streams yet.
- `project.mk`, `project.py`: Makefile-based project builder (`NAME`, `TITLE`,
  `DESCRIPTION`, `ICON`, `USE_LIBC`, `APP_SOURCES`, `CFLAGS`, `CXXFLAGS`),
  including `api/include/c++` and `-fno-threadsafe-statics` for C++ sources
- `build_app.sh`, `evoker/tools/build_app.py`: build one source file into EV2I
- `evoker/tools/evimg.py`: EV2I parser/builder and ELF relocation extraction
- `evoker/tools/convimg.py`: convimg-lite PNG/YAML asset converter emitting
  CE-style 8bpp GraphX sprites and 1555 palettes (needs Pillow; PyYAML for
  config files); supports the common fixed-palette, transparent-index,
  automatic-palette, glob and C output subset
- `evoker/tools/zx7.py`: ZX7 encoder/decoder used by tests and tooling
- `font_ce.bin` and `font_ce_spacing.bin`: font tables derived from GraphX
  (BSD-2-Clause; see `../THIRD_PARTY_NOTICES.md`)
- `template/app_template.c`: starter app for the direct `app_main(AppAPI *)` API

Limitations: there are still no `FILE` streams, `wchar.h`, C++ STL
containers/streams, full 8bpp indexed drawing surface, or hardware keypad
interrupts. `%e` and `%g` use `%f` formatting, and out-of-range float exponents
print `err`.

## Build an app

### Makefile project (recommended, CE-style)

Copy `examples/hello` or `examples/legacy` and run `make`. A project sets:

```make
NAME = hello
TITLE = Hello
DESCRIPTION = Console greeting
USE_LIBC = 1
include ../../api/project.mk
```

Sources are discovered under `src/` (or set `APP_SOURCES`). The build writes
`bin/NAME.bin` (EV2I) and `bin/NAME.evapp` (EVAP v2). `USE_LIBC=auto` enables
the C runtime when a compiled app object defines `main` (comments and strings
do not count); `USE_LIBC=0` builds a direct `app_main(AppAPI *)` app;
`USE_LIBC=1` forces the C runtime. Ordinary C++ `main()` is supported: Clang's
mangled `main` symbol is renamed with `llvm-objcopy`/`arm-none-eabi-objcopy`.
The build automatically links the compiler runtime archive (`libgcc`) for
helpers such as soft-float conversions, 64-bit division, and `popcount`;
`crt0.S` supplies `__aeabi_uldivmod`.

With `USE_LIBC=1`, `crt0.S` receives the image base and heap bounds from the
loader, runs `.init_array`, calls `main()`, runs `.fini_array`, and returns the
status via `exit()`/`_Exit()`. `printf`/`puts` write to a 40x24 text console on
the frame buffer; include `evo_runtime.h` for the AppAPI pointer, heap helpers
and `evo_printf_at()`. Existing 256-byte saved-data slots remain available via
`api->save_read/write/size`.

### Single source file (legacy entry)

    cd api
    ./build_app.sh template/app_template.c myapp.bin

An app exports `app_main(AppAPI *api)` using the `EVO_ENTRY` macro. It may use
global data, BSS and pointer tables now that the loader applies word fixups;
return when the user presses CLEAR and call `api->present()` after drawing.
Save slots persist across reboots automatically. API v5 adds `api->key_down(key)`
for held-key checks; check `api_version >= 5` before using it.

## Install

Install a single app without rebuilding EVOKER:

    python3 ../installer/install.py --app myapp.evapp

or pass an EV2I binary and let the installer wrap it with metadata:

    python3 ../installer/install.py --app myapp.bin --title "MY APP" --desc "Short description"

`--title` defaults to the filename, `--icon` takes 16 hex digits, and `--slot`
picks an archive slot (`a`..`p`). Apps up to the 64 KiB initialized-image limit
(plus up to 60 KiB BSS/heap) can be installed this way. You can also pack a
standalone `.evapp` file with `evoker/tools/pack_app.py` and pass it to `--app`
without metadata flags.

See the comments in `evo_api.h`, `evo_lib.h` and `include/evo_runtime.h` for
available functions. Working examples are in `../examples` and `../apps`.

To include an app in the prebuilt EVOKER package, add it to `apps/apps.json`
with `evoker/tools/new_app.py`, then run:

    python3 evoker/tools/build_all.py --apps myapp

Leave out `--apps` to include every app in the manifest.
