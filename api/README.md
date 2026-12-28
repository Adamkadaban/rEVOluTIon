# EVOKER SDK

SDK for building native Thumb-2 apps for EVOKER using a CE-style C runtime.

## Toolchain model

- Every app uses one format and is one archive file. As with flash applications
  on the CE, code and constants run in place from the archive and are never
  copied, so they do not use RAM and can be as large as the free archive.
- Initialized data, BSS, heap and stack are in RAM. While an app runs it has
  all the free RAM: about 300 KB with a back buffer, or 450 KB without one
  (50 KB less on OS 7.1). `malloc` gets whatever the app does not use otherwise.
- EVOKER lists every app it finds in the archive, sorted by title. The file name
  does not matter.
- The app image (`EVXA`, see `evoker/tools/evimg.py`) has the code and constants,
  the initial data, and a list of data words that hold addresses. The loader
  (`evoker/sdk/app_loader.c`) copies the data and adjusts those words on each
  launch, because the archive moves files when it collects garbage.
- An installable `.evapp` file is the image behind the launcher title,
  description and icon.
- Builds need GCC for ARM (`arm-none-eabi-gcc` or `arm-linux-gnueabihf-gcc`) and
  Python 3. `ld.lld` is used when it is installed.

## Files

- `evo_api.h`: AppAPI v6 function table
- `evo_lib.h`: drawing, text, icon, and framebuffer helpers
- Standard headers added for calculator apps: `inttypes.h`, `stdbit.h`
  (C23 bit utilities), `stdckdint.h`, `byteswap.h`, `alloca.h`, plus extended
  `string.h`, `stdlib.h`, and `stdio.h` (`asprintf`, `perror`)
- `evo_keys.h`: held keys, key presses and quick taps for games
- `app.ld`: linker script
- `crt0.S`, `include/`, `libc/`: C runtime for hosted-style `int main(void)` apps
  (string/memory plus CE-style extensions such as `memccpy`, `memmem`,
  `memrchr`, `stpcpy`, `strcasestr`, `strsep`; ctype; stdlib with
  `strtol`/`strtoll`/`strtoul`/`strtoull`, `lldiv`, `qsort`, `bsearch`, and a
  first-fit `malloc`/`calloc`/`realloc`/`free` heap over the rest of the free RAM;
  `printf`/`snprintf`/`asprintf` on nanoprintf; `sscanf`; `strtod`; `setjmp`; files; `perror`; a 40x24 text
  console; `exit`/`atexit`/`at_quick_exit`/`quick_exit`/C++ destructor
  handling).
- CE-style compatibility layers:
  - `tice.h`: the parts of the CE's OS headers that make sense here: `os_GetCSC`,
    `os_GetKey`, `os_ClrHome`, `os_PutStrFull`, `delay`, `msleep`, `randInt`,
    `rtc_Time` and similar. There are no OS variables, real numbers, LCD, timer or
    interrupt registers, and no USB.
  - `keypadc.h`: `kb_Scan`, `kb_ScanGroup`, `kb_AnyKey`, `kb_Data`,
    `kb_IsDown`, key constants, and scanning modes backed by `api->key_down`.
    CE keypad interrupts and the ON key are not available on Evo.
  - `graphx.h`: the GraphX API with 8bpp palette indexes. As on the CE there is a
    screen and a buffer, reachable through `gfx_vram` and `gfx_vbuffer`, and palette
    changes apply to what is already on the screen. The two images use 150 KB of RAM.
    `gfx_SwapDraw` swaps at most 60 times per second. What is drawn to the screen
    appears when the program waits or reads keys. While GraphX is active, do not draw
    with the AppAPI or `printf`.
  - `fontlibc.h`: proportional fonts and font packs made with the CE's `convfont`
  - `fileioc.h`: `ti_Open`, `ti_Read`, `ti_Write`, `ti_GetDataPtr`, `ti_Detect` and
    the other AppVar functions, on archive files. Other variable types are not
    available. The differences from the CE are listed in the header.
  - `math.h`: all of C99, with `float` and `double` precision. The CPU has no
    floating-point unit, so the `float` functions are about six times as fast.
  - `time.h`: `clock()` in milliseconds, `time()` from the calculator's time of day,
    without its date, and the calendar functions
  - `compression.h`: ZX7, ZX0 and LZ4 decompression with the CE's names, and the
    bounds-checked `evo_zx7_decompress()`
- C++: programs use the compiler's own library headers with C++17, such as
  `<vector>`, `<string>`, `<map>`, `<algorithm>`, `<memory>` and `<functional>`.
  `libcxx/support.cpp` has the functions behind them. Exceptions and RTTI are off, so
  an error like a bad index in `at()` ends the program with a message. There are no
  streams, threads or `<regex>`; use `<cstdio>`. If the compiler has no C++ headers
  (on Debian and Ubuntu, `libstdc++-arm-none-eabi-dev` or, in older releases,
  `libstdc++-arm-none-eabi-newlib`), the small set in `include/c++/` is used.
- `project.mk`, `project.py`: Makefile-based project builder
- `build_app.sh`, `evoker/tools/build_app.py`: build one source file
- `evoker/tools/evimg.py`: app image checker and ELF conversion
- `evoker/tools/convimg.py`: convimg-lite PNG/YAML asset converter emitting
  CE-style 8bpp GraphX sprites and 1555 palettes (needs Pillow; PyYAML for
  config files); supports the common fixed-palette, transparent-index,
  automatic-palette, glob and C output subset
- `evoker/tools/zx7.py`: ZX7 encoder/decoder used by tests and tooling
- `font_ce.bin` and `font_ce_spacing.bin`: font tables derived from GraphX
  (BSD-2-Clause; see `../THIRD_PARTY_NOTICES.md`)
- `template/app_template.c`: starter app for the direct `app_main(AppAPI *)` API

Limitations: there is no `stdin`, wide character input or output, or hardware keypad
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

Sources are discovered under `src/`. The build writes `bin/NAME.evapp`, which you
can install, and `bin/NAME.bin`, the bare app image. With the calculator
connected, `make install` builds and installs in one step.

The other settings are optional:

- `ICON`: launcher icon, a 16x16 PNG file, or 16 hex digits for a monochrome
  8x8 icon.
- `USE_LIBC`: `auto` (default) uses the C runtime when the app defines `main`,
  `0` builds a direct `app_main(AppAPI *)` app, `1` forces the C runtime
- `APP_SOURCES`: source files, instead of all of `src/`
- `CFLAGS`, `CXXFLAGS`: more compiler flags, for C and C++ or C++ only
- `HEAP_MIN`: minimum heap in bytes. EVOKER refuses to launch the app if less
  RAM is free.
- `STACK_SIZE`: stack size in bytes (default: 16384). EVOKER reports stack
  overflow on exit.
- `DIRECT_SCREEN = 1`: draw directly to the screen without a back buffer. Frees
  150 KB of RAM and makes `api->present()` a no-op. Enabled by default when using
  GraphX (which has its own buffer); set to `0` to disable.
- `FILES`: data files for `make install`, as `NAME=path` (see below)
- `FILE_PREFIX`: name prefix for the app's data files (e.g. `DOOM` for
  `DOOMA`, `DOOMS1`). EVOKER counts them toward the app's size and deletes them
  with the app. Python programs and AppVars are excluded.
- `FILE_NAME`: name of the app file on the calculator, up to 8 letters or digits.
  By default it comes from `NAME`.

With the C runtime, `crt0.S` runs constructors, calls `main()`, and returns to
EVOKER when it ends or calls `exit()`. The screen starts white, and
`printf`/`puts` write to a 40x24 text console. Include `evo_runtime.h` for the
AppAPI pointer, heap helpers and `evo_printf_at()`. Ordinary C++ `main()` works.
The compiler's own runtime library is linked for soft-float, 64-bit division and
similar helpers.

### Held keys

`evo_keys.h` reads all keys at once for games. Unlike `api->key_down()` alone, it
does not miss taps that are shorter than a frame:

```c
static EvoKeys keys;
for (;;) {
    evo_keys_scan(api, &keys);
    if (keys.quit || evo_key_pressed(&keys, K_CLEAR)) return 0;
    if (evo_key_held(&keys, K_LEFT)) x--;
}
```

`keys.quit` is set when the user presses 2nd and ON to turn the calculator off.
Call `evo_keys_settle(api, &keys)` before a menu using `api->wait_key()` so the
opening key press isn't read again.

### Port a CE program

Most programs that use GraphX, `keypadc`, `fileioc` and `fontlibc` build without
changes. Keep `src/` and replace the makefile with the one above. Run the CE
toolchain's `convimg`, `convfont` and `convbin` first if the project uses them; their
C output and `.8xv` files work here. `int` has 32 bits instead of 24, and code that
writes to CE hardware addresses has to be replaced.

### Data files

Levels, saved games and other data can be archive files of their own. With the C
runtime, use `fopen()` and the rest of `stdio.h`, or the CE's `fileioc.h`:

```c
FILE *f = fopen("SCORES", "w");
if (!f || fprintf(f, "%d\n", best) < 0 || fclose(f)) puts("Not saved.");
```

Names have 1 to 8 letters or digits, starting with a letter. A file that is open
for writing stays in RAM and is stored when it is closed, so check the result of
`fclose()`. Unchanged files are not rewritten.

Direct `app_main` apps, and apps that want the data in place, use the AppAPI:

```c
u32 size;
const u8 *levels = api->file_find("LEVELS", &size);   /* 0 if it is missing */
```

`api->file_write(name, data, size)` writes a file, `api->file_delete(name)`
deletes one, `api->file_next` iterates over all files, and `api->file_space()`
returns the largest single file size that fits (up to 1 MB). `file_write` never
triggers garbage collection (since the running app lives in the archive) and
returns `-2` if the archive is full; overwritten files occupy space until EVOKER
reclaims it on exit when space runs low.

Use files for saves and scores. A computer can read them once the app has exited, and
the installer's `--backup` copies them. The four 256-byte slots of `api->save_read` and
`api->save_write` are shared by all apps and cannot be copied.

EVOKER writes 16 bytes (`EVF1`, then zeros) before the contents of a file and skips
them when an app reads it. A computer that reads the file sees them. Files sent from a
computer do not need them.

Store files from a computer with `FILES` and `make install`, or directly. `.8xv`
AppVar files work as well:

    python3 ../installer/install.py --file LEVELS=levels.bin

`apps/doom` uses all of this: 2.4 MB of data files, 220 KB of code in the archive,
and about 380 KB of RAM.

### Single source file (legacy entry)

    cd api
    ./build_app.sh template/app_template.c myapp.bin

An app exports `app_main(AppAPI *api)` using the `EVO_ENTRY` macro. It returns
when the user presses CLEAR, and calls `api->present()` after drawing. Saved
slots persist across reboots. API v5 added `api->key_down(key)` and v6 the archive
file functions.

## Install

Install a single app without rebuilding EVOKER:

    python3 ../installer/install.py --app myapp.evapp

or pass an app image and let the installer wrap it with metadata:

    python3 ../installer/install.py --app myapp.bin --title "MY APP" --desc "Short description"

`--title` defaults to the file name, `--icon` takes a 16x16 PNG file, and `--name`
sets the file name on the calculator. Installing an app again replaces it. You can
also pack a standalone `.evapp` file with `evoker/tools/pack_app.py`.

Apps built for EVOKER 1.2.x or older have to be built again. Their source code does
not need changes.

See the comments in `evo_api.h`, `evo_lib.h` and `include/evo_runtime.h` for
available functions. Working examples are in `../examples` and `../apps`.

To include an app in the prebuilt EVOKER package, add it to `apps/apps.json`
with `evoker/tools/new_app.py`, then run:

    python3 evoker/tools/build_all.py --apps myapp

Leave out `--apps` to include every app in the manifest.
