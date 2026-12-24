# Evo projects

From the SDK root, run `make -C examples/hello` for libc or
`make -C examples/legacy` for direct `EVO_ENTRY` (`app_main`) access.
Use GNU Make, Python 3.8+, ARM GCC or Clang (`CC=clang`), and ld.lld
or arm-none-eabi-ld. Each build produces `bin/NAME.bin` (EV2I) and
`bin/NAME.evapp` (EVAP v2) inside the project. `make image` skips
packaging; `make clean` removes those outputs and `build/NAME`.

Copy either project and adjust its include path. Set NAME (file stem),
TITLE (defaults to NAME), DESCRIPTION, and optionally ICON (16 hex digits
for an 8×8 bitmap). Sources are discovered recursively in `src/`, or
set `APP_SOURCES = src/main.c src/widget.cpp`. Use CFLAGS and EXTRA_CFLAGS
for C and C++, CXXFLAGS for C++ only. C++ is freestanding without a
standard C++ runtime; ordinary `main()` is supported, while direct
`EVO_ENTRY`/`app_main` symbols should use C linkage. USE_LIBC defaults
to auto when libc sources and crt0.S exist; force 1 for main or 0 for
app_main. Legacy here refers to the entry signature, not the package.

Unlike a fixed-address CE build, Evo links at zero. The loader copies
the initialized image (64 KiB maximum) into resident scratch and adds
the load base to listed aligned pointer words. BSS and heap share
60 KiB starting at offset 0x10000. Budget about 4 KiB for stack use;
avoid large locals and deep recursion.
