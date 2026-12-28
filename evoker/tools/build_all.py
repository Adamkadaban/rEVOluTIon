#!/usr/bin/env python3
"""Build the EVOKER launcher, resident core, selected apps, and installer package.

The launcher is position-independent resident code linked into the core. Apps
are compiled by build_app.py and packed into .evapp files, which EVOKER runs in
place from the archive.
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


# Handles for variables created while EVOKER is loaded, 4 bytes of RAM each.
SPARE_HANDLES = 1000

LLVM_TOOLS = ['ld.lld', 'llvm-objcopy', 'llvm-objdump', 'llvm-nm']
CC = None

# The launcher runs in place inside the resident core, so it keeps the flat
# layout with writable data in the image. api/app.ld is for apps.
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


def release_version(value=None):
    """Use an explicit version, the nearest reachable release tag, or the packaged one."""
    if value is not None:
        if not evopack.is_release_version(value):
            raise SystemExit(f'invalid version {value!r}: use a tag such as v2.2.0 '
                             f'(up to {evopack.VERSION_MAX} characters)')
        return value
    if (ROOT / '.git').exists():        # an extracted ZIP can be inside another repository
        try:
            tag = subprocess.run(['git', 'describe', '--tags', '--abbrev=0', '--match', 'v[0-9]*'],
                                 cwd=ROOT, capture_output=True, text=True, check=False)
            if tag.returncode == 0 and evopack.is_release_version(tag.stdout.strip()):
                return tag.stdout.strip()
        except OSError:
            pass                        # Git is not installed
    manifest = JAILBREAK / 'package.json'
    try:
        packaged = json.loads(manifest.read_text()).get('version')
    except (OSError, ValueError, AttributeError):
        packaged = None
    if evopack.is_release_version(packaged):
        return packaged
    raise SystemExit('could not determine the release version: fetch Git tags or use --version v2.2.0')


def build_launcher(src, out, version):
    """Compile the launcher as raw position-independent resident code."""
    src_path = str((ROOT / src).resolve())
    out_path = str(Path(out).resolve())
    obj = str(Path(out_path).with_suffix('.o'))
    elf = str(Path(out_path).with_suffix('.elf'))
    run([CC, '-mcpu=cortex-m33+nodsp', '-mthumb',
         '-mfloat-abi=soft', '-Os', '-fPIC', '-msingle-pic-base', '-mpic-register=r9',
         '-ffreestanding', '-nostdlib', '-fno-builtin', '-fno-stack-protector',
         '-fno-tree-loop-distribute-patterns', '-fvisibility=hidden',
         '-fno-zero-initialized-in-bss', '-fno-asynchronous-unwind-tables',
         '-fno-unwind-tables', '-fno-common', '-I', str(API), '-I', str(BUILD),
         f'-DEVOKER_VERSION="{version}"',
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


def build_app_loader(out, defines=()):
    """Compile sdk/app_loader.c as a position-independent blob for the core."""
    obj, elf = BUILD / 'app_loader.o', BUILD / 'app_loader.elf'
    run([CC, '-mcpu=cortex-m33+nodsp', '-mthumb', '-mfloat-abi=soft', '-Os', '-fPIC',
         '-msingle-pic-base', '-mpic-register=r9', '-ffreestanding', '-fno-builtin',
         '-fno-tree-loop-distribute-patterns', '-fvisibility=hidden',
         '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-fno-unwind-tables',
         *defines, '-I', str(API), '-c', str(RUNTIME / 'app_loader.c'), '-o', str(obj)])
    script = BUILD / 'launcher.ld'
    run(['ld.lld', '-T', str(script), '--entry=app_run', '-o', str(elf), str(obj)])
    run(['llvm-objcopy', '-O', 'binary', str(elf), str(out)])
    if 'R_ARM_ABS32' in run(['llvm-objdump', '-r', str(obj)]).stdout:
        raise SystemExit('app_loader.c must not store addresses')
    size = Path(out).stat().st_size
    if size > evopack.APP_LOADER_MAX:
        raise SystemExit(f'app loader is {size:#x} bytes, max {evopack.APP_LOADER_MAX:#x}')
    return size


def build_app(app):
    """Compile one bundled app and return its .evapp file."""
    name = app['name']
    if (ROOT / 'apps' / name / 'Makefile').exists():
        return build_project(name)
    src = ROOT / 'apps' / name / f'{name}.c'
    if not src.exists():
        raise SystemExit(f'missing source for selected app {name}: {src}')
    out = BUILD / f'{name}.bin'
    out.unlink(missing_ok=True)
    run([sys.executable, str(TOOLS / 'build_app.py'), str(src), str(out), '--cc', CC])
    icon = src.with_name('icon.png')
    try:
        return evopack.build_app_package(out.read_bytes(), app['title'], app['desc'],
                                         icon if icon.is_file() else app.get('icon'),
                                         files=app.get('files'))
    except (OSError, ValueError) as exc:
        raise SystemExit(f'build_app.py produced no valid app for {name}: {exc}') from exc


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
    if len(chosen) > evopack.CATALOG_CAPACITY:
        raise SystemExit(f'too many apps (max {evopack.CATALOG_CAPACITY})')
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
           '    @ Free copies whose app was uninstalled since the last restart: nothing',
           '    @ points to those. A block is its size in words, its handle, then data; the',
           '    @ handle holds the data address. Each copy has its own handle and a mark.',
           '    movw    r6, #0xB214                     @ heap state',
           '    movt    r6, #0x2009',
           'old_walk:',
           '    ldr     r7, [r6, #48]                   @ handle table',
           '    ldr     r1, [r6, #24]                   @ lowest block, or 0',
           '    cbz     r1, old_done',
           'old_next:',
           '    cmp     r1, r7',
           '    bhs     old_done',
           '    ldrd    r2, r3, [r1]',
           '    cmp     r2, #2',
           '    bls     old_done',
           '    sub.w   r12, r3, r7                     @ also rejects handles below it',
           '    cmp.w   r12, #0x4000',
           '    bhs     old_done',
           '    tst     r3, #3',
           '    bne     old_done',
           '    ldr.w   r12, [r3]',
           '    sub.w   r12, r12, #8',
           '    cmp     r12, r1',
           '    bne     old_done',
           '    sub.w   r12, r7, r1',
           '    cmp.w   r2, r12, lsr #2',
           '    bhi     old_done',
           '    cmp.w   r2, #0x1000',
           '    blo     old_skip',
           f'    ldr.w   r0, [r1, #{8 + evopack.INSTALL_HANDLE_OFF}]',
           '    cmp     r0, r3',
           '    bne     old_skip',
           f'    ldr.w   r0, [r1, #{8 + evopack.INSTALL_MARK_OFF}]',
           '    cmp     r0, #0x5A',
           '    bne     old_skip',
           '    movs    r0, #0                          @ never find it twice',
           f'    str.w   r0, [r1, #{8 + evopack.INSTALL_MARK_OFF}]',
           '    mov     r0, r3',
           '    ldr     r3, [r5, #24]',
           '    blx     r3',
           '    b       old_walk',
           'old_skip:',
           '    add.w   r1, r1, r2, lsl #2',
           '    b       old_next',
           'old_done:',
           '    @ Allocate a small guard block above the resident so the topmost',
           '    @ downward-heap block is not the resident itself.',
           '    ldr     r0, [r5, #44]',
           '    cbz     r0, no_guard',
           '    movs    r0, #3',
           '    movs    r1, #16',
           '    ldr     r3, [r5, #28]',
           '    blx     r3',
           'no_guard:',
           '    @ The OS packs the downward heap below its handle table, so the resident',
           '    @ would move whenever the table or a block above it changes size.',
           '    @ First the table: hold spare handles while the resident gets the lowest',
           '    @ one, then free them. The table keeps its size, and every variable made',
           f'    @ later reuses one. The table only grows again after {SPARE_HANDLES} of them.',
           '    @ Each spare block holds the handle of the one before.',
           '    movs    r7, #0',
           f'    movw    r6, #{SPARE_HANDLES}',
           'spare_take:',
           '    movs    r0, #1',
           '    movs    r1, #4',
           '    ldr     r3, [r5, #28]',
           '    blx     r3',
           '    cbz     r0, spare_taken',
           '    mov     r8, r0',
           '    ldr     r3, [r5, #32]',
           '    blx     r3',
           '    str     r7, [r0]',
           '    mov     r7, r8',
           '    subs    r6, r6, #1',
           '    bne     spare_take',
           'spare_taken:',
           '    @ Allocate the resident from the downward heap (type 3).',
           '    ldr     r0, [r5, #40]',
           '    mov     r1, r10',
           '    ldr     r3, [r5, #28]',
           '    blx     r3',
           '    str     r0, [r4, #0]',
           'spare_give:',
           '    cbz     r7, spare_given',
           '    mov     r0, r7',
           '    ldr     r3, [r5, #32]',
           '    blx     r3',
           '    mov     r8, r7',
           '    ldr     r7, [r0]',
           '    mov     r0, r8',
           '    ldr     r3, [r5, #24]',
           '    blx     r3',
           '    b       spare_give',
           'spare_given:',
           '    ldr     r0, [r4, #0]',
           '    cmp     r0, #0',
           '    beq     si_fail',
           '    ldr     r3, [r5, #32]',
           '    blx     r3',
           '    @ Then the blocks above, such as the file index, which shrinks when a',
           '    @ file is deleted: slide them below the resident. Leave everything',
           '    @ alone unless each block up to the table looks as above.',
           '    movw    r6, #0xB214                     @ heap state',
           '    movt    r6, #0x2009',
           '    ldr     r7, [r6, #48]                   @ handle table',
           '    sub.w   r8, r0, #8                      @ resident block',
           '    ldr.w   r9, [r8]',
           '    lsl.w   r9, r9, #2                      @ its bytes',
           '    add.w   r10, r8, r9                     @ first block above',
           '    mov     r1, r10',
           'lift_check:',
           '    cmp     r1, r7',
           '    beq     lift_checked',
           '    bhi     lift_done',
           '    ldrd    r2, r3, [r1]',
           '    cmp     r2, #2',
           '    bls     lift_done',
           '    sub.w   r12, r3, r7                     @ also rejects handles below it',
           '    cmp.w   r12, #0x4000',
           '    bhs     lift_done',
           '    tst     r3, #3',
           '    bne     lift_done',
           '    ldr.w   r12, [r3]',
           '    sub.w   r12, r12, #8',
           '    cmp     r12, r1',
           '    bne     lift_done',
           '    sub.w   r12, r7, r1',
           '    cmp.w   r2, r12, lsr #2',
           '    bhi     lift_done',
           '    add.w   r1, r1, r2, lsl #2',
           '    b       lift_check',
           'lift_checked:',
           '    cmp     r10, r7',
           '    beq     lift_done',
           '    mrs     r11, primask',
           '    cpsid   i',
           '    mov     r1, r10',
           'lift_handles:',
           '    ldrd    r2, r3, [r1]',
           '    ldr.w   r12, [r3]',
           '    sub.w   r12, r12, r9',
           '    str.w   r12, [r3]',
           '    add.w   r1, r1, r2, lsl #2',
           '    cmp     r1, r7',
           '    bne     lift_handles',
           'lift_copy:',
           '    ldr     r2, [r10], #4',
           '    str     r2, [r8], #4',
           '    cmp     r10, r7',
           '    bne     lift_copy',
           '    ldr     r3, [r4, #0]',
           '    lsr.w   r2, r9, #2',
           '    strd    r2, r3, [r8]',
           '    add.w   r12, r8, #8',
           '    str.w   r12, [r3]',
           '    msr     primask, r11',
           'lift_done:',
           '    ldr     r0, [r4, #0]',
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
    runtime = (RUNTIME / 'runtime.S').read_text()
    extra = (RUNTIME / 'runtime_extra.S').read_text()
    runtime = runtime.replace('.include "sdk/runtime_extra.S"', extra)
    runtime = runtime.replace('sdk/font_ce.bin', 'api/font_ce.bin')
    lines = [runtime, '']
    lines.append(f'    .org 0x{evopack.APP_LOADER_OFF:X}')
    lines.append('    .p2align 2')
    lines.append('    .thumb_func')
    lines.append('app_loader:')
    lines.append('    .incbin "evoker/build/app_loader.bin"')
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
    lines.append(f'    .org 0x{evopack.LAUNCHER_OFF:X}')
    lines.append('launcher_entry:')
    lines.append('    .incbin "evoker/build/launcher.bin"')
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
        'fw_resolve': evopack.RESOLVER_OFF,
        'fw_slots': 0x23F0,
        'api_checkpoint': evopack.PERSIST_API_CHECKPOINT_OFF,
        'app_loader': evopack.APP_LOADER_OFF,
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


def build_project(name):
    """Build an app that has its own Makefile and return its .evapp file."""
    project = ROOT / 'apps' / name
    result = subprocess.run(['make', '-C', str(project), '-s', f'CC={CC}'],
                            capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(f'{name} build failed:\n{result.stdout}{result.stderr}')
    return evopack.validate_app_package((project / 'bin' / f'{name}.evapp').read_bytes())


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


def write_package(out_dir, selected, core, alloc, launcher_size, doom=None, version=None):
    out = package_output_dir(out_dir)
    version = release_version(version)
    out.mkdir(parents=True, exist_ok=True)
    for old in list(out.glob('evo*.8xpy2')) + [out / 'installtile.py']:
        if old.is_file():
            old.unlink()
    apps_dir = out / 'apps'
    apps_dir.mkdir(exist_ok=True)
    for old in [*apps_dir.glob('*.bin'), *apps_dir.glob('*.evapp')]:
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
    for app in selected:
        data = build_app(app)
        rel = f"apps/{app['name']}.evapp"
        (out / rel).write_bytes(data)
        app_entries.append({
            'id': app['name'],
            'title': app['title'],
            'desc': app['desc'],
            **file_entry(rel, data),
        })

    package = {
        'format': evopack.PACKAGE_FORMAT,
        'version': version,
        'os': list(evopack.SUPPORTED_OS_VERSIONS),
        'core': file_entry('core.bin', core),
        'alloc': file_entry('alloc_payload.bin', alloc),
        'assets': assets,
        'apps': app_entries,
    }
    if doom:
        (out / 'apps/doom.evapp').write_bytes(doom)
        package['doom'] = file_entry('apps/doom.evapp', doom)
    # Keep the package manifest compact and deterministic.
    (out / 'package.json').write_text(json.dumps(package, indent=2) + '\n')

    # Reload and compose a full payload to validate the generated package.
    package = evopack.load_package(out)
    resident, _, _ = evopack.build_install_payload(out, package)
    print('package:', len(app_entries), 'apps, resident', f'{len(resident):#x}', 'bytes')
    return package


def main():
    parser = argparse.ArgumentParser(description='Build EVOKER apps and installer package')
    parser.add_argument('--apps', nargs='+',
                        help='app ids to build (default: all manifest apps); comma or space separated')
    parser.add_argument('--out', default=str(JAILBREAK), help='package output directory')
    parser.add_argument('--version', help='release tag (default: latest reachable Git tag, or package version)')
    args = parser.parse_args()
    global CC
    selected = parse_selection(args)
    package_output_dir(args.out)
    version = release_version(args.version)
    CC = find_cc()
    if not CC:
        raise SystemExit(
            'missing C compiler: install arm-none-eabi-gcc or arm-linux-gnueabihf-gcc,'
            ' or set CC to the compiler path'
        )
    check_tools(CC)
    BUILD.mkdir(exist_ok=True)

    build_launcher('evoker/launcher/launcher.c', str(BUILD / 'launcher.bin'), version)
    launcher_size = (BUILD / 'launcher.bin').stat().st_size
    print('launcher', launcher_size, 'bytes at', hex(evopack.LAUNCHER_OFF))
    print('app loader', build_app_loader(BUILD / 'app_loader.bin'), 'bytes at',
          hex(evopack.APP_LOADER_OFF))
    core = build_core(launcher_size)
    alloc = build_alloc_payload().read_bytes()
    print('core', f'{len(core):#x}', 'bytes; alloc payload', len(alloc), 'bytes')
    doom = build_project('doom')
    print('doom', len(doom), 'bytes')
    write_package(args.out, selected, core, alloc, launcher_size, doom, version)
    print('built package for', ', '.join(a['name'] for a in selected))


if __name__ == '__main__':
    main()
