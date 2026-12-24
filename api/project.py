"""Project adapter for Evo app builds.

The project Makefile sets NAME, TITLE, DESCRIPTION, ICON, CFLAGS, CXXFLAGS,
EXTRA_CFLAGS, APP_SOURCES and USE_LIBC, then includes api/project.mk.
Sources are discovered recursively under src/ when APP_SOURCES is empty.
USE_LIBC=auto enables the C runtime when an app object defines main().
"""
from pathlib import Path
import os
import re
import shlex
import shutil
import subprocess
import sys

api = Path(__file__).resolve().parent
tools = api.parent / "evoker" / "tools"
env = os.environ
name = env["NAME"]
if not re.fullmatch(r"[\w-]+", name):
    sys.exit("NAME must contain only letters, digits, underscores or hyphens")
image = Path("bin") / (name + ".bin")
package = image.with_suffix(".evapp")
work = Path("build") / name

sys.path.insert(0, str(tools))
import evimg  # noqa: E402
from build_app import find_libgcc  # noqa: E402


def run(*args):
    subprocess.run(args, check=True)


def discover(root):
    if not root.exists():
        return []
    return sorted(p for p in root.rglob("*")
                  if p.suffix in {".c", ".cpp", ".cc", ".cxx", ".S", ".s"} and p.is_file())


def find_cc():
    if env.get("CC"):
        parts = shlex.split(env["CC"])
        found = shutil.which(parts[0]) if parts else None
        if not found:
            sys.exit(f"CC compiler not found: {env['CC']}")
        return found
    for candidate in ("arm-none-eabi-gcc", "arm-linux-gnueabihf-gcc", "clang"):
        found = shutil.which(candidate)
        if found:
            return found
    sys.exit("No ARM C compiler found; install arm-none-eabi-gcc or set CC")


def find_ld():
    explicit = env.get("LD")
    if explicit:
        parts = shlex.split(explicit)
        found = shutil.which(parts[0]) if parts else None
        if not found:
            sys.exit(f"LD linker not found: {explicit}")
        return found
    for candidate in ("ld.lld", "ld.lld-19", "arm-none-eabi-ld", "arm-linux-gnueabihf-ld"):
        found = shutil.which(candidate)
        if found:
            return found
    sys.exit("No ARM linker found; install lld or arm-none-eabi-binutils")


def find_objcopy():
    for candidate in ("llvm-objcopy", "arm-none-eabi-objcopy",
                      "arm-linux-gnueabihf-objcopy", "objcopy"):
        found = shutil.which(candidate)
        if found:
            return found
    return None


def object_symbols(path):
    """Defined global/weak symbol names from a relocatable ELF object."""
    elf = evimg.Elf(path.read_bytes(), 1)
    names = set()
    for i, section in enumerate(elf.sections):
        if section[1] != 2:
            continue
        strings = elf.contents(section[6], 3)
        for sym_name, _, _, info, _, shndx in elf.symbols(i):
            if shndx and (info >> 4):
                names.add(elf.string(strings, sym_name).decode("ascii", "replace"))
    return names


def normalize_cpp_main(path, source):
    if source.suffix not in (".cpp", ".cc", ".cxx", ".C"):
        return
    symbols = object_symbols(path)
    if "main" in symbols:
        return
    mangled = sorted(s for s in symbols if s.startswith("_Z4main"))
    if len(mangled) != 1:
        return
    objcopy = find_objcopy()
    if not objcopy:
        sys.exit("C++ main() with this compiler needs llvm-objcopy or arm-none-eabi-objcopy")
    run(objcopy, "--redefine-sym", f"{mangled[0]}=main", str(path))


def build():
    app_sources = ([Path(p) for p in shlex.split(env.get("APP_SOURCES", ""))]
                   or discover(Path("src")))
    if not app_sources:
        sys.exit("No app sources found under src/ or APP_SOURCES")
    mode = env.get("USE_LIBC", "auto")
    if mode not in ("auto", "0", "1"):
        sys.exit("USE_LIBC must be auto, 0 or 1")

    cc = find_cc()
    extra_c = shlex.split(env.get("CFLAGS", "")) + shlex.split(env.get("EXTRA_CFLAGS", ""))
    extra_cxx = shlex.split(env.get("CXXFLAGS", ""))
    if "clang" in Path(cc).name.lower():
        flags = ["--target=armv8m.main-none-eabi", "-mcpu=cortex-m33+nodsp+nofp", "-mno-movt"]
    else:
        flags = ["-mcpu=cortex-m33+nodsp", "-mword-relocations"]
    flags += ("-mthumb -mfloat-abi=soft -Os -fno-pic -fno-pie -ffreestanding "
              "-ffunction-sections -fdata-sections -fno-stack-protector "
              "-fno-asynchronous-unwind-tables -fno-unwind-tables -fno-common").split()
    flags += ["-I", str(api), "-I", str(api / "include"), "-I", str(api / "include" / "c++")]

    work.mkdir(parents=True, exist_ok=True)
    app_objects = []
    for i, source in enumerate(app_sources):
        obj = work / f"app_{i}_{source.stem}.o"
        options = []
        if source.suffix == ".c":
            options += ["-std=gnu11"] + extra_c
        elif source.suffix in (".cpp", ".cc", ".cxx"):
            options += ["-std=gnu++17", "-fno-exceptions", "-fno-rtti",
                        "-fno-threadsafe-statics"] + extra_c + extra_cxx
        run(cc, *flags, *options, "-c", str(source), "-o", str(obj))
        if mode != "0":
            normalize_cpp_main(obj, source)
        app_objects.append(obj)

    if mode == "auto":
        runtime = any("main" in object_symbols(obj) for obj in app_objects)
    else:
        runtime = mode == "1"

    objects = list(app_objects)
    if runtime:
        if not (api / "crt0.S").exists():
            sys.exit("Missing api/crt0.S")
        crt_obj = work / "crt0.o"
        run(cc, *flags, "-c", str(api / "crt0.S"), "-o", str(crt_obj))
        libc_objs = []
        libc_flags = flags + ["-I", str(api / "libc")]
        for source in discover(api / "libc"):
            obj = work / f"libc_{source.stem}.o"
            run(cc, *libc_flags, "-std=gnu11", *extra_c, "-c", str(source), "-o", str(obj))
            libc_objs.append(obj)
        objects = [crt_obj, *app_objects, *libc_objs]

    ld = find_ld()
    elf = work / "app.elf"
    link = [ld, "--emit-relocs", "--gc-sections", "-T", str(api / "app.ld"),
            "--entry", "_start" if runtime else "app_main", *map(str, objects),
            "-o", str(elf)]
    runtime_archive = find_libgcc(cc, flags)
    if runtime_archive:
        link.append(runtime_archive)
    run(*link)

    image.parent.mkdir(parents=True, exist_ok=True)
    image.write_bytes(evimg.build_ev2i_from_elf(elf.read_bytes()))


if len(sys.argv) < 2 or sys.argv[1] not in ("image", "package", "clean"):
    sys.exit("usage: project.py image|package|clean")

if sys.argv[1] == "clean":
    for path in (image, package):
        path.unlink(missing_ok=True)
    if work.exists():
        shutil.rmtree(work)
elif sys.argv[1] == "image":
    build()
    if image.read_bytes()[:4] != b"EV2I":
        sys.exit("Expected EV2I; update SDK tools")
else:
    if not image.exists():
        build()
    icon = env.get("ICON")
    cmd = [sys.executable, str(tools / "pack_app.py"), str(image), str(package),
           "--title=" + env.get("TITLE", env["NAME"]),
           "--desc=" + env.get("DESCRIPTION", "")]
    if icon:
        cmd.append("--icon=" + icon)
    run(*cmd)
