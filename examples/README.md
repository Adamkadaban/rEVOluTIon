# Evo projects

From the SDK root, run `make -C examples/hello` for libc or
`make -C examples/legacy` for direct `EVO_ENTRY` (`app_main`) access.
Use GNU Make, Python 3.8+ and `arm-none-eabi-gcc`. Each build produces
`bin/NAME.evapp` inside the project, and `make install` sends it to a
connected calculator. `make clean` removes the outputs.

Copy either project and adjust its include path. Set NAME (file stem),
TITLE (defaults to NAME), DESCRIPTION, and optionally ICON (16 hex digits
for an 8×8 bitmap). Sources are discovered recursively in `src/`, or
set `APP_SOURCES = src/main.c src/widget.cpp`. Use CFLAGS and EXTRA_CFLAGS
for C and C++, CXXFLAGS for C++ only. Ordinary `main()` is supported in C++, while direct
`EVO_ENTRY`/`app_main` symbols should use C linkage. USE_LIBC defaults
to auto when libc sources and crt0.S exist; force 1 for main or 0 for
app_main. Legacy here refers to the entry signature, not the package.

`examples/files` saves data in the archive with `stdio.h` and `fileioc.h`.

`examples/graphics` uses GraphX and the C++ library.

`examples/large` is a self test of the app loader. It checks code and
constants in the archive, a 200 KB allocation and archive files.

Code and constants run in place from the archive, so only data, BSS, heap
and stack use RAM. The stack is 16 KB unless the project sets STACK_SIZE.
See `api/README.md` for all settings.
