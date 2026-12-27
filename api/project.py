"""Project adapter for Evo app builds.

The project Makefile sets the variables listed in api/README.md and includes
api/project.mk. Sources are discovered recursively under src/ when APP_SOURCES
is empty. USE_LIBC=auto enables the C runtime when an app object defines main().
"""
from concurrent.futures import ThreadPoolExecutor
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
import build_app  # noqa: E402
import evimg  # noqa: E402


def discover(root):
    if not root.exists():
        return []
    return sorted(p for p in root.rglob("*")
                  if p.suffix in {".c", ".cpp", ".cc", ".cxx", ".S", ".s"} and p.is_file())


def find_objcopy():
    for candidate in ("llvm-objcopy", "arm-none-eabi-objcopy",
                      "arm-linux-gnueabihf-objcopy", "objcopy"):
        found = shutil.which(candidate)
        if found:
            return found
    return None


def object_symbols(path, defined=True):
    """Global and weak symbols that a relocatable ELF object defines, or only names."""
    elf = evimg.Elf(path.read_bytes(), 1)
    names = set()
    for i, section in enumerate(elf.sections):
        if section[1] != 2:
            continue
        strings = elf.contents(section[6], 3)
        for sym_name, _, _, info, _, shndx in elf.symbols(i):
            if bool(shndx) == defined and (info >> 4):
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
    subprocess.run([objcopy, "--redefine-sym", f"{mangled[0]}=main", str(path)], check=True)


def number(key, default):
    try:
        value = int(env.get(key) or default, 0)
    except ValueError:
        sys.exit(f"{key} must be a number")
    if value < 0 or value % 4:
        sys.exit(f"{key} must be a multiple of 4")
    return value


def build():
    sources = [Path(p) for p in shlex.split(env.get("APP_SOURCES", ""))] or discover(Path("src"))
    if not sources:
        sys.exit("No app sources found under src/ or APP_SOURCES")
    mode = env.get("USE_LIBC", "auto")
    if mode not in ("auto", "0", "1"):
        sys.exit("USE_LIBC must be auto, 0 or 1")
    heap_min, stack_size = number("HEAP_MIN", "0"), number("STACK_SIZE", hex(evimg.DEFAULT_STACK))

    cc, ld = build_app.find_cc(), build_app.find_ld()
    extra = shlex.split(env.get("CFLAGS", "")) + shlex.split(env.get("EXTRA_CFLAGS", ""))
    extra_cxx = shlex.split(env.get("CXXFLAGS", ""))
    work.mkdir(parents=True, exist_ok=True)

    def compile_all(sources, prefix, options):
        objects = [work / f"{prefix}{i}_{source.stem}.o" for i, source in enumerate(sources)]
        with ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
            list(pool.map(lambda job: build_app.compile_source(cc, *job, options, extra_cxx),
                          zip(sources, objects)))
        return objects

    objects = compile_all(sources, "app_", extra)
    if mode != "0":
        for obj, source in zip(objects, sources):
            normalize_cpp_main(obj, source)
    runtime = mode == "1" or mode == "auto" and any("main" in object_symbols(o) for o in objects)
    direct = env.get("DIRECT_SCREEN", "auto")
    if direct == "auto":
        # GraphX has its own images, so it does not need EVOKER's back buffer.
        direct = str(int(any(name.startswith("gfx_") for o in objects for name in object_symbols(o, False))))
    flags = evimg.FLAG_DIRECT_SCREEN if direct == "1" else 0
    if runtime:
        libc = [api / "crt0.S", *discover(api / "libc")]
        if any(s.suffix in build_app.CXX_SUFFIXES for s in sources) and build_app.cxx_library(cc):
            libc.append(api / "libcxx/support.cpp")
        objects = compile_all(libc, "libc_", [*extra, "-I", str(api / "libc")]) + objects

    data = build_app.link_app(cc, ld, objects, work / "app.elf",
                              "_start" if runtime else "app_main", heap_min, stack_size, flags)
    h = evimg.validate(data)
    print(f"{name}: {h['text_size']} bytes of code and constants, {h['data_size']} data + "
          f"{h['bss_size']} BSS in RAM")
    image.parent.mkdir(parents=True, exist_ok=True)
    image.write_bytes(data)


def pack():
    build()
    cmd = [sys.executable, str(tools / "pack_app.py"), str(image), str(package),
           "--title=" + env.get("TITLE", name), "--desc=" + env.get("DESCRIPTION", "")]
    if env.get("ICON"):
        cmd.append("--icon=" + env["ICON"])
    if env.get("FILE_PREFIX"):
        cmd.append("--file-prefix=" + env["FILE_PREFIX"])
    subprocess.run(cmd, check=True)


def install():
    pack()
    cmd = [sys.executable, str(api.parent / "installer" / "install.py"), "--app", str(package)]
    for spec in shlex.split(env.get("FILES", "")):
        cmd += ["--file", spec]
    if env.get("FILE_NAME"):
        cmd += ["--name", env["FILE_NAME"]]
    sys.exit(subprocess.run(cmd).returncode)


def clean():
    for path in (image, package):
        path.unlink(missing_ok=True)
    if work.exists():
        shutil.rmtree(work)


actions = {"image": build, "package": pack, "install": install, "clean": clean}
if len(sys.argv) != 2 or sys.argv[1] not in actions:
    sys.exit("usage: project.py " + "|".join(actions))
try:
    actions[sys.argv[1]]()
except (build_app.BuildError, ValueError) as exc:
    sys.exit(f"error: {exc}")
except subprocess.CalledProcessError as exc:
    sys.exit(exc.returncode)
