"""Compile and link EVOKER apps.

As a program, builds one source file. api/project.py uses the same functions for
Makefile projects.
"""
import argparse
import functools
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if __package__:
    from . import evimg
else:
    import evimg

API = Path(__file__).resolve().parents[2] / "api"
COMPILERS = ("arm-none-eabi-gcc", "arm-linux-gnueabihf-gcc")
LINKERS = ("ld.lld", "ld.lld-19", "arm-none-eabi-ld", "arm-linux-gnueabihf-ld")
CXX_SUFFIXES = (".cpp", ".cc", ".cxx", ".C")

# Code reads every address from a table in RAM (r9), so it can run from any
# place in the archive. The Evo's Cortex-M33 has no FPU and no DSP instructions.
FLAGS = ("-mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft "
         "-fPIC -msingle-pic-base -mpic-register=r9 -mno-pic-data-is-text-relative "
         "-fvisibility=hidden -Os -ffreestanding -ffunction-sections -fdata-sections "
         "-fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables "
         "-fno-common").split()
HOSTED_FLAGS = [flag for flag in FLAGS if flag != "-ffreestanding"]
CXX_FLAGS = ["-std=gnu++17", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"]
INCLUDES = [x for d in (API, API / "include", API / "include" / "c++") for x in ("-I", str(d))]


class BuildError(Exception):
    pass


def _find(explicit, candidates, missing):
    if explicit:
        found = shutil.which(str(explicit))
        if not found:
            raise BuildError(f"{explicit} not found")
        return found
    for name in candidates:
        found = shutil.which(name)
        if found:
            return found
    raise BuildError(missing)


def find_cc(explicit=None):
    cc = _find(explicit or os.getenv("CC"), COMPILERS,
               "no ARM compiler found; install arm-none-eabi-gcc or set CC")
    if "clang" in Path(cc).name.lower():
        raise BuildError("Clang cannot build Evo apps; install arm-none-eabi-gcc or set CC")
    return cc


def find_ld(explicit=None):
    return _find(explicit or os.getenv("LD"), LINKERS,
                 "no ARM linker found; install lld or arm-none-eabi-binutils")


def find_libgcc(cc):
    out = subprocess.check_output([cc, *FLAGS, "-print-libgcc-file-name"], text=True).strip()
    if not Path(out).is_file():
        raise BuildError(f"{cc} has no compiler runtime library")
    return out


@functools.lru_cache(maxsize=None)
def cxx_library(cc):
    """Options for the C++ library headers of the compiler, or None if they do not work.

    They come before the SDK's C headers, which they include in turn. api/libcxx replaces
    the compiler's library.
    """
    probe = [cc, *HOSTED_FLAGS, *CXX_FLAGS, "-x", "c++", "-"]
    found = subprocess.run([*probe, "-E", "-v"], input="", capture_output=True, text=True).stderr
    start, end = "#include <...> search starts here:", "End of search list."
    if start not in found or end not in found:
        return None
    folders = [line.strip() for line in found.split(start)[1].split(end)[0].splitlines()]
    folders = [f for f in folders if "c++" in Path(f).parts]
    order = [API / "include/libstdc++", *folders, API / "include"]
    options = ["-nostdinc++", "-I", str(API),
               *(x for f in order for x in ("-isystem", str(f)))]
    test = "#include <vector>\n#include <string>\n#include <map>\nstd::map<std::string, std::vector<int>> m;\n"
    check = subprocess.run([*probe, *options, "-fsyntax-only"], input=test,
                           capture_output=True, text=True)
    return options if folders and not check.returncode else None


def compile_source(cc, source, obj, options=(), cxx_options=()):
    """Compile one C, C++ or assembly file."""
    flags, language = FLAGS, INCLUDES
    if Path(source).suffix in CXX_SUFFIXES:
        library = cxx_library(cc)
        flags = HOSTED_FLAGS if library else FLAGS
        language = [*CXX_FLAGS, *(library or INCLUDES), *options, *cxx_options]
    elif Path(source).suffix == ".c":
        language = [*INCLUDES, "-std=gnu11", *options]
    subprocess.run([cc, *flags, *language, "-c", str(source), "-o", str(obj)], check=True)


def link_app(cc, ld, objects, elf, entry, heap_min=0, stack_size=evimg.DEFAULT_STACK, flags=0):
    """Link objects and return the app image."""
    subprocess.run([ld, "--emit-relocs", "--gc-sections", "-T", str(API / "app.ld"),
                    "-z", "noexecstack", "--entry", entry, "-o", str(elf), *map(str, objects), find_libgcc(cc)],
                   check=True)
    return evimg.from_elf(Path(elf).read_bytes(), heap_min, stack_size, flags)


def build_app(source, output, cc=None, keep_temp=False, ld=None):
    """Build a single-file app with `EVO_ENTRY` or `_start`, without the C library."""
    cc, ld = find_cc(cc), find_ld(ld)
    tmp = Path(tempfile.mkdtemp(dir=Path(output).resolve().parent))
    try:
        obj = tmp / "app.o"
        compile_source(cc, source, obj)
        entry = evimg.object_entry(obj.read_bytes())
        data = link_app(cc, ld, [obj], tmp / "app.elf", entry)
        Path(output).write_bytes(data)
        return data
    finally:
        if keep_temp:
            print(tmp)
        else:
            shutil.rmtree(tmp)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("output")
    parser.add_argument("--cc")
    parser.add_argument("--ld")
    parser.add_argument("--keep-temp", action="store_true")
    args = parser.parse_args()
    try:
        build_app(**vars(args))
    except (BuildError, OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"error: {exc}")
