"""Build one freestanding ARM app."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

if __package__:
    from . import evimg
else:
    import evimg

API = Path(__file__).resolve().parents[2] / "api"
GCC_RUNTIME_PROBE = ("-mcpu=cortex-m33+nodsp", "-mthumb", "-mfloat-abi=soft")


def find_libgcc(cc, flags=()):
    """Return the compiler runtime archive needed for shared ABI helpers."""
    probes = []
    if cc:
        probes.append((str(cc), list(flags)))
    for name in ("arm-none-eabi-gcc", "arm-linux-gnueabihf-gcc"):
        path = shutil.which(name)
        if path:
            probes.append((path, list(GCC_RUNTIME_PROBE)))
    for probe, probe_flags in probes:
        try:
            out = subprocess.check_output(
                [probe, *probe_flags, "-print-libgcc-file-name"],
                text=True, stderr=subprocess.DEVNULL,
            ).strip()
        except (OSError, subprocess.CalledProcessError):
            continue
        if out and Path(out).is_file():
            return out
    if cc and "clang" in Path(str(cc)).name:
        try:
            resource = Path(subprocess.check_output(
                [str(cc), "--print-resource-dir"], text=True,
                stderr=subprocess.DEVNULL).strip())
        except (OSError, subprocess.CalledProcessError):
            resource = None
        if resource:
            matches = sorted((resource / "lib").glob("*/libclang_rt.builtins.a"))
            for match in matches:
                if "arm" in match.parent.name:
                    return str(match)
    return None


def build_app(source, output, cc=None, keep_temp=False, ld=None):
    cc = str(cc or os.getenv("CC") or shutil.which("arm-none-eabi-gcc") or "clang")
    ld = ld or shutil.which("ld.lld") or shutil.which("ld.lld-19") or "arm-none-eabi-ld"
    flags = ("-mthumb -mfloat-abi=soft -Os -fno-pic -fno-pie -ffreestanding "
             "-ffunction-sections -fdata-sections -fno-stack-protector "
             "-fno-asynchronous-unwind-tables -fno-unwind-tables -fno-common").split()
    if "clang" in Path(cc).name:
        flags += ["--target=armv8m.main-none-eabi", "-mcpu=cortex-m33+nodsp+nofp", "-mno-movt"]
    else:
        flags += ["-mcpu=cortex-m33+nodsp", "-mword-relocations"]
    if Path(source).suffix in (".cpp", ".cc", ".cxx", ".C"):
        flags += ["-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"]
    tmp = Path(tempfile.mkdtemp(dir=Path(output).resolve().parent))
    try:
        obj, elf = tmp/"app.o", tmp/"app.elf"
        subprocess.run([cc, *flags, "-I", API, "-I", API / "include",
                        "-I", API / "include" / "c++", "-c", source, "-o", obj],
                       env=dict(os.environ, TMPDIR=str(tmp)), check=True)
        entry = evimg.object_entry(obj.read_bytes())
        runtime = find_libgcc(cc, flags)
        link = [ld, "--emit-relocs", "--gc-sections", "-T", API/"app.ld",
                "--entry", entry, "-o", elf, obj]
        if runtime:
            link.append(runtime)
        subprocess.run(link, check=True)
        data = evimg.build_ev2i_from_elf(elf.read_bytes())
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
    try:
        build_app(**vars(parser.parse_args()))
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))
