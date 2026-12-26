#!/usr/bin/env python3
"""Build the EVOKER launcher, resident core, selected apps, and installer package.

The launcher is position-independent resident code linked into the core. Apps
are compiled by build_app.py into EV2I images that the resident loader copies
to its scratch region and relocates at launch.
"""
import argparse, hashlib, json, os, re, shutil, subprocess, sys
from pathlib import Path

EVOKER = Path(__file__).resolve().parents[1]
ROOT = EVOKER.parent
BUILD = EVOKER / 'build'
API = ROOT / 'api'
RUNTIME = EVOKER / 'sdk'
JAILBREAK = ROOT / 'jailbreak'
TOOLS = EVOKER / 'tools'
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import evopack
import profiles

ALL_APPS = json.loads((ROOT / 'apps/apps.json').read_text())


LLVM_TOOLS = ['ld.lld', 'llvm-objcopy', 'llvm-objdump', 'llvm-nm']
CC = None

# The launcher runs in place inside the resident core, so it keeps the flat
# layout with writable data in the image. api/app.ld is for EV2I apps only.
LAUNCHER_LD = """SECTIONS {
  . = 0;
  .text : { *(.text.entry) *(.text*) *(.rodata*) *(.data*) *(.bss*) }
  .got : { *(.got) *(.got.*) }
  ASSERT(SIZEOF(.got) == 0, "launcher requires a GOT; use file-local data")
  /DISCARD/ : { *(.ARM.exidx*) *(.comment*) *(.ARM.attributes*) *(.note*) }
}
"""


WINDOWS_EXES = ('.exe', '.cmd', '.bat', '.com')


def _is_executable(path):
    if not path.is_file():
        return False
    if os.name == 'nt':
        return path.suffix.lower() in WINDOWS_EXES
    return os.access(path, os.X_OK)


def resolve_tool(name):
    p = shutil.which(name)
    if p:
        return os.path.abspath(p)
    if os.name == 'nt' and not name.lower().endswith(WINDOWS_EXES):
        p = shutil.which(name + '.exe')
        if p:
            return os.path.abspath(p)
    path = Path(name)
    if _is_executable(path):
        return os.path.abspath(path)
    if os.name == 'nt' and path.suffix.lower() not in WINDOWS_EXES:
        path = Path(name + '.exe')
        if _is_executable(path):
            return os.path.abspath(path)
    return None


def find_cc():
    env_cc = os.environ.get('CC')
    if env_cc:
        return env_cc
    for name in ('arm-linux-gnueabihf-gcc', 'arm-none-eabi-gcc'):
        if resolve_tool(name):
            return name
    return None


def check_tools(cc):
    missing = [t for t in LLVM_TOOLS if not resolve_tool(t)]
    if not resolve_tool(cc):
        missing.insert(0, cc)
    if missing:
        raise SystemExit(
            'missing build tool(s): ' + ', '.join(missing)
            + '\ninstall LLVM and arm-none-eabi-gcc (or arm-linux-gnueabihf-gcc),'
            + ' or set CC to the compiler path'
        )


def run(cmd, cwd=ROOT):
    exe = resolve_tool(cmd[0])
    if exe:
        cmd = [exe, *cmd[1:]]
    try:
        r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    except FileNotFoundError as exc:
        raise SystemExit(f'missing build tool: {cmd[0]}') from exc
    if r.returncode != 0:
        print('CMD FAILED:', ' '.join(map(str, cmd)))
        print(r.stdout); print(r.stderr)
        raise SystemExit(1)
    return r


def build_launcher(src, out):
    """Compile the launcher as raw position-independent resident code."""
    src_path = str((ROOT / src).resolve())
    out_path = str(Path(out).resolve())
    obj = str(Path(out_path).with_suffix('.o'))
    elf = str(Path(out_path).with_suffix('.elf'))
    run([CC, '-mcpu=cortex-m33+nodsp', '-mthumb',
         '-mfloat-abi=soft', '-Os', '-fPIC', '-msingle-pic-base', '-mpic-register=r9',
         '-ffreestanding', '-nostdlib', '-fno-builtin', '-fno-stack-protector',
         '-fno-zero-initialized-in-bss', '-fno-asynchronous-unwind-tables',
         '-fno-unwind-tables', '-fno-common', '-I', str(API), '-I', str(BUILD),
         '-c', src_path, '-o', obj])
    script = BUILD / 'launcher.ld'
    script.write_text(LAUNCHER_LD)
    run(['ld.lld', '-T', str(script), '--entry=app_main', '-o', elf, obj])
    run(['llvm-objcopy', '-O', 'binary', elf, out_path])
    rr = run(['llvm-objdump', '-r', obj])
    bad = [l for l in rr.stdout.splitlines() if ('R_ARM_ABS32' in l or 'MOVW_ABS' in l or 'MOVT_ABS' in l)]
    if bad:
        print('ERROR: absolute data/code relocation in', src)
        print('\n'.join(bad[:10]))
        raise SystemExit('fix static pointer tables: generate strings/icons at runtime')
    # The Evo's Cortex-M33 does not accept DSP multiply-accumulate instructions.
    dd = run(['llvm-objdump', '--triple=thumbv8m.main-none-eabi', '--mcpu=cortex-m33', '-d', obj])
    dsp = [l for l in dd.stdout.splitlines() if re.search(r'\b(smla(?!l)|smls(?!l)|smul(?!l)|smuad|smusd|smml)', l)]
    if dsp:
        print('ERROR: DSP instruction emitted in', src)
        print('\n'.join(dsp[:10]))
        raise SystemExit('compile with -mcpu=cortex-m33+nodsp')


def build_app(src, out):
    """Compile one app with build_app.py and return its validated EV2I bytes."""
    src_path = (ROOT / src).resolve()
    out_path = Path(out).resolve()
    out_path.unlink(missing_ok=True)
    run([sys.executable, str(TOOLS / 'build_app.py'), str(src_path), str(out_path), '--cc', CC])
    try:
        data = out_path.read_bytes()
        evopack.validate_ev2i_file(data)
    except (OSError, ValueError) as exc:
        raise SystemExit(f'build_app.py produced no valid EV2I image for {src}: {exc}') from exc
    return data


def select_archive_apps(sizes):
    """Choose apps to install in archive slots from {app id: EV2I file size}.

    Picks up to five of the largest apps whose EVAP v2 package fits the archive
    bound, always leaving at least one app resident. Keeps the input order.
    """
    candidates = [
        app_id for app_id, size in sizes.items()
        if size <= evopack.EV2I_MAX_SIZE
        and evopack.APP_HEADER_SIZE + size <= evopack.APP_PACKAGE_MAX
    ]
    count = min(5, max(0, len(sizes) - 1))
    chosen = set(sorted(candidates, key=lambda a: (-sizes[a], a))[:count])
    return [app_id for app_id in sizes if app_id in chosen]


def check_sdk_offsets():
    """Reject SDK sources whose DYNAMIC_OFF disagrees with evopack's layout."""
    for path in sorted(RUNTIME.glob('*.S')):
        for value in re.findall(r'^\s*\.equ\s+DYNAMIC_OFF\s*,\s*(\w+)', path.read_text(), re.M):
            if int(value, 0) != evopack.DYNAMIC_OFF:
                raise SystemExit(f'{path.name} has DYNAMIC_OFF {value}, '
                                 f'expected {evopack.DYNAMIC_OFF:#x}')


def parse_selection(args):
    names = [a['name'] for a in ALL_APPS]
    duplicates = sorted({name for name in names if names.count(name) > 1})
    if duplicates:
        raise SystemExit('duplicate app name(s) in apps/apps.json: ' + ', '.join(duplicates))
    if args.apps is None:
        chosen = list(ALL_APPS)
    else:
        wanted = []
        for item in args.apps:
            wanted.extend(x for x in re.split(r'[\s,]+', item) if x)
        by_name = {a['name']: a for a in ALL_APPS}
        missing = [n for n in wanted if n not in by_name]
        if missing:
            raise SystemExit('unknown app(s): ' + ', '.join(missing)
                             + '\navailable: ' + ', '.join(by_name))
        wanted_set = set(wanted)
        chosen = [a for a in ALL_APPS if a['name'] in wanted_set]
    if not chosen:
        raise SystemExit('select at least one app')
    if len(chosen) > evopack.MAX_APPS:
        raise SystemExit(f'too many apps (max {evopack.MAX_APPS})')
    return chosen


def build_alloc_payload():
    out = ['    .syntax unified', '    .thumb', '    .text', '    .global _start', '_start:',
           '    push    {r3-r11, lr}',
           '    adr.w   r4, results',
           '    bl      size_load',
           '    b.w     alloc_main',
           '    .org    0x84',
           'size_load:',
           f'    movw    r1, #:lower16:{evopack.APPS_START}',
           f'    movt    r1, #:upper16:{evopack.APPS_START}',
           '    bx      lr',
           '    .org    0x100',
           'results:',
           '    .space  0x20',
           '    .org    0x120',
           'profiles:',
           f'    .word   {len(profiles.PROFILES)}']
    for prof in profiles.ordered_profiles():
        words = [
            prof["os_sig0"], prof["os_sig1"], prof["os_id_word"],
            prof["row_source_cell"], prof["stock_row_table"],
            prof["app_dir"], prof["free"], prof["alloc"], prof["resolve"],
            prof["stock_row_count"] * 16 + 6,
            prof["alloc_type"],
            prof["alloc_guard"],
        ]
        out.append('    .word   ' + ', '.join(f'0x{w:X}' for w in words))
    out += [
           '    .p2align 2',
           'alloc_main:',
           '    mov     r10, r1',
           '    movw    r5, #0x0000',
           '    movt    r5, #0x0038',
           '    ldr     r0, [r5]',
           '    movw    r1, #0xB83D',
           '    movt    r1, #0x96F3',
           '    cmp     r0, r1',
           '    bne     ap_fail',
           '    ldr     r6, [r5, #0x14]',
           '    ldr     r7, [r5, #0x18]',
           '    movw    r11, #0x0000',
           '    movt    r11, #0x0052',
           '    ldr.w   r11, [r11]',
           '    adr.w   r5, profiles',
           '    ldr     r8, [r5], #4',
           'sp_loop:',
           '    cmp     r8, #0',
           '    beq     ap_fail',
           '    ldr     r0, [r5]',
           '    cmp     r0, r6',
           '    bne     sp_next',
           '    ldr     r0, [r5, #4]',
           '    cmp     r0, r7',
           '    bne     sp_next',
           '    ldr     r0, [r5, #8]',
           '    cmp     r0, r11',
           '    beq     sp_found',
           'sp_next:',
           '    adds    r5, r5, #48',
           '    subs    r8, r8, #1',
           '    b       sp_loop',
           'ap_fail:',
           '    movs    r0, #1',
           '    pop     {r3-r11, pc}',
           'sp_found:',
           '    ldr     r1, [r5, #12]',
           '    ldr     r0, [r1]',
           '    ldr     r2, [r5, #16]',
           '    cmp     r0, r2',
           '    beq     no_prev',
           '    ldr     r3, [r5, #36]',
           '    ldrh    r1, [r0, r3]',
           '    movw    r2, #0xE0D5',
           '    cmp     r1, r2',
           '    bne     no_prev',
           '    ldr     r1, [r5, #20]',
           '    ldr     r2, [r1]',
           '    cbz     r2, no_prev',
           '    ldr     r0, [r2, #0]',
           '    movs    r1, #0xB7',
           '    cmp     r0, r1',
           '    bne     no_prev',
           '    ldr     r1, [r2, #20]',
           '    movw    r0, #0x4F43',
           '    movt    r0, #0x4556',
           '    cmp     r1, r0',
           '    bne     no_prev',
           '    ldr     r0, [r2, #24]',
           '    cbz     r0, no_prev',
           '    ldr     r3, [r5, #24]',
           '    blx     r3',
           'no_prev:',
           '    @ Allocate a small guard block above the resident so the topmost',
           '    @ downward-heap block is not the resident itself.',
           '    ldr     r0, [r5, #44]',
           '    cbz     r0, no_guard',
           '    movs    r0, #3',
           '    movs    r1, #16',
           '    ldr     r3, [r5, #28]',
           '    blx     r3',
           'no_guard:',
           '    @ Allocate the resident from the downward heap (type 3).',
           '    ldr     r0, [r5, #40]',
           '    mov     r1, r10',
           '    ldr     r3, [r5, #28]',
           '    blx     r3',
           '    str     r0, [r4, #0]',
           '    cbz     r0, si_fail',
           '    ldr     r3, [r5, #32]',
           '    blx     r3',
           '    str     r0, [r4, #4]',
           'si_fail:',
           '    movs    r0, #1',
           '    pop     {r3-r11, pc}']
    src = BUILD / 'alloc_payload.S'
    src.write_text('\n'.join(out) + '\n')
    run([CC, '-mcpu=cortex-m33+nodsp', '-mthumb', '-c', str(src),
         '-o', str(BUILD / 'alloc_payload.o')])
    run(['llvm-objcopy', '-O', 'binary', '--only-section=.text',
         str(BUILD / 'alloc_payload.o'), str(BUILD / 'alloc_payload.bin')])
    return BUILD / 'alloc_payload.bin'


def build_core(launcher_size):
    if launcher_size > evopack.LAUNCHER_MAX:
        raise SystemExit(f'launcher size {launcher_size:#x} exceeds reserved '
                         f'{evopack.LAUNCHER_MAX:#x}')
    check_sdk_offsets()
    runtime = (RUNTIME / 'runtime.S').read_text()
    extra = (RUNTIME / 'runtime_extra.S').read_text()
    runtime = runtime.replace('.include "sdk/runtime_extra.S"', extra)
    runtime = runtime.replace('sdk/font_ce.bin', 'api/font_ce.bin')
    lines = [runtime, '']
    lines.append(f'    .org 0x{evopack.LAUNCHER_OFF:X}')
    lines.append('launcher_entry:')
    lines.append('    .incbin "evoker/build/launcher.bin"')
    lines.append(f'    .org 0x{evopack.DYNAMIC_OFF:X}')
    lines.append('    .p2align 2')
    lines.append((RUNTIME / 'dynamic.S').read_text())
    lines.append(f'    .org 0x{evopack.RESOLVER_OFF:X}')
    lines.append((RUNTIME / 'resolver.S').read_text())
    lines.append(f'    .org 0x{evopack.HEADER_OFF:X}')
    lines.append('resident_header:')
    lines.append(f'    .space 0x{evopack.HEADER_SIZE:X}')
    lines.append(f'    .org 0x{evopack.CATALOG_OFF:X}')
    lines.append('app_catalog:')
    lines.append(f'    .space 0x{evopack.CATALOG_SIZE:X}')
    lines.append(f'    .org 0x{evopack.PERSIST_OFF:X}')
    lines.append((RUNTIME / 'persistence.S').read_text())
    lines.append(f'    .org 0x{evopack.APP_PTRS_OFF:X}')
    lines.append('    .p2align 2')
    lines.append('app_ptrs:')
    lines.append('    .space 0x40')
    lines.append(f'    .org 0x{evopack.KEY_DOWN_OFF:X}')
    lines.append('    .p2align 2')
    lines.append((RUNTIME / 'key_down.S').read_text())
    lines.append(f'    .org 0x{evopack.SAVE_PS_OFF:X}')
    lines.append((RUNTIME / 'save_ps.S').read_text())
    lines.append('    .org 0x7020')
    lines.append('fw_profiles_data:')
    lines.append('    .incbin "evoker/build/fw_profiles.bin"')
    (BUILD / 'fw_profiles.bin').write_bytes(profiles.profile_bytes())
    resident_s = BUILD / 'resident_core.S'
    resident_s.write_text('\n'.join(lines) + '\n')
    run([CC, '-mcpu=cortex-m33+nodsp', '-mthumb', '-c', str(resident_s),
         '-o', str(BUILD / 'resident_core.o')])
    run(['llvm-objcopy', '-O', 'binary', '--only-section=.text',
         str(BUILD / 'resident_core.o'), str(BUILD / 'resident_core.bin')])
    symtab = run(['llvm-nm', '-n', str(BUILD / 'resident_core.o')]).stdout

    def sym_offset(name):
        for line in symtab.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[-1] == name:
                return int(parts[0], 16)
        raise SystemExit(f'missing symbol {name} in resident core object')

    checks = {
        'resident_header': evopack.HEADER_OFF,
        'app_catalog': evopack.CATALOG_OFF,
        'post_install': evopack.POST_INSTALL_OFF,
        'dynamic_scan': evopack.DYNAMIC_OFF,
        'fw_resolve': evopack.RESOLVER_OFF,
        'fw_slots': 0x23F0,
        'api_checkpoint': evopack.PERSIST_API_CHECKPOINT_OFF,
        'app_ptrs': evopack.APP_PTRS_OFF,
        'api_key_down': evopack.KEY_DOWN_OFF,
        'save_ps_block': evopack.SAVE_PS_OFF,
        'api_save_size_tramp': evopack.SAVE_PS_OFF,
        'api_save_write_tramp': evopack.SAVE_PS_OFF + 8,
        'api_save_read_tramp': evopack.SAVE_PS_OFF + 0x10,
    }
    for name, expect in checks.items():
        got = sym_offset(name)
        if got != expect:
            raise SystemExit(f'{name} at {got:#x}, expected {expect:#x}')
    core = bytearray((BUILD / 'resident_core.bin').read_bytes())
    if len(core) > evopack.APPS_START:
        raise SystemExit(f'resident core {len(core):#x} exceeds {evopack.APPS_START:#x}')
    core.extend(b'\0' * (evopack.APPS_START - len(core)))
    return bytes(core)


def file_entry(rel, data):
    return {'file': rel, 'sha256': hashlib.sha256(data).hexdigest(), 'size': len(data)}


def package_output_dir(out_dir):
    out = Path(out_dir).resolve()
    if out == ROOT or ROOT.is_relative_to(out):
        raise SystemExit(f'refusing to write package output into {out}')
    protected = [EVOKER, API, RUNTIME, ROOT / 'apps', ROOT / 'installer', BUILD]
    for path in protected:
        if path == out or path.is_relative_to(out) or out.is_relative_to(path):
            raise SystemExit(f'refusing to write package output into {out}')
    return out


def write_package(out_dir, selected, core, alloc, launcher_size):
    out = package_output_dir(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    for old in list(out.glob('evo*.8xpy2')) + [out / 'installtile.py']:
        if old.is_file():
            old.unlink()
    apps_dir = out / 'apps'
    apps_dir.mkdir(exist_ok=True)
    for old in apps_dir.glob('*.bin'):
        if old.is_file():
            old.unlink()
    assets_dir = out / 'assets'
    assets_dir.mkdir(exist_ok=True)
    for old in assets_dir.glob('*.bin'):
        if old.is_file():
            old.unlink()

    core_path = out / 'core.bin'
    core_path.write_bytes(core)
    alloc_path = out / 'alloc_payload.bin'
    alloc_path.write_bytes(alloc)

    asset_sources = {
        'icon_n': EVOKER / 'proto/icon_n.bin',
        'icon_s': EVOKER / 'proto/icon_s.bin',
        'font_spacing': ROOT / 'api/font_ce_spacing.bin',
    }
    assets = {}
    for name, src in asset_sources.items():
        data = src.read_bytes()
        rel = f'assets/{src.name}'
        (out / rel).write_bytes(data)
        assets[name] = entry = file_entry(rel, data)
        entry.pop('size', None)

    app_entries = []
    built_sizes = {}
    for app in selected:
        name = app['name']
        src_path = ROOT / 'apps' / name / f'{name}.c'
        if not src_path.exists():
            raise SystemExit(f'missing source for selected app {name}: {src_path}')
        bin_path = BUILD / f'{name}.bin'
        data = build_app(f'apps/{name}/{name}.c', bin_path)
        rel = f'apps/{name}.bin'
        (out / rel).write_bytes(data)
        built_sizes[name] = len(data)
        app_entries.append({
            'id': name,
            'title': app['title'],
            'desc': app['desc'],
            'icon': app.get('icon', '00ff81818181ff00'),
            **file_entry(rel, data),
        })

    # Keep the resident image small enough that Python's startup heap still fits.
    # Archive apps are loaded from flash into the shared scratch region.
    archive_order = select_archive_apps(built_sizes)

    package = {
        'format': evopack.PACKAGE_FORMAT,
        'os': list(evopack.SUPPORTED_OS_VERSIONS),
        'core': file_entry('core.bin', core),
        'alloc': file_entry('alloc_payload.bin', alloc),
        'assets': assets,
        'apps': app_entries,
        'archive_apps': archive_order,
    }
    # Keep the package manifest compact and deterministic.
    (out / 'package.json').write_text(json.dumps(package, indent=2) + '\n')

    # Reload and compose a full payload to validate the generated package.
    package = evopack.load_package(out)
    ids = [a['id'] for a in package['apps']]
    resident, _, _ = evopack.build_install_payload(out, package, ids)
    resident_ids, archive_ids = evopack.partition_apps(package, ids)
    print('package:', len(app_entries), 'apps,', len(archive_ids), 'archive,',
          'resident', f'{len(resident):#x}', 'bytes')
    return package


def main():
    parser = argparse.ArgumentParser(description='Build EVOKER apps and installer package')
    parser.add_argument('--apps', nargs='+',
                        help='app ids to build (default: all manifest apps); comma or space separated')
    parser.add_argument('--out', default=str(JAILBREAK), help='package output directory')
    args = parser.parse_args()
    global CC
    selected = parse_selection(args)
    package_output_dir(args.out)
    CC = find_cc()
    if not CC:
        raise SystemExit(
            'missing C compiler: install arm-none-eabi-gcc or arm-linux-gnueabihf-gcc,'
            ' or set CC to the compiler path'
        )
    check_tools(CC)
    BUILD.mkdir(exist_ok=True)

    build_launcher('evoker/launcher/launcher.c', str(BUILD / 'launcher.bin'))
    launcher_size = (BUILD / 'launcher.bin').stat().st_size
    print('launcher', launcher_size, 'bytes at', hex(evopack.LAUNCHER_OFF))
    core = build_core(launcher_size)
    alloc = build_alloc_payload().read_bytes()
    print('core', f'{len(core):#x}', 'bytes; alloc payload', len(alloc), 'bytes')
    write_package(args.out, selected, core, alloc, launcher_size)
    print('built package for', ', '.join(a['name'] for a in selected))


if __name__ == '__main__':
    main()
