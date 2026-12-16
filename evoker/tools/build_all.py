#!/usr/bin/env python3
import os, subprocess, struct, shutil, sys, importlib.util, re
from pathlib import Path
from launcher_manifest import generate

EVOKER = Path(__file__).resolve().parents[1]
ROOT = EVOKER.parent
BUILD = EVOKER / 'build'
API = ROOT / 'api'
RUNTIME = EVOKER / 'sdk'
JAILBREAK = ROOT / 'jailbreak'
import json
MANIFEST = json.loads((ROOT / 'apps/apps.json').read_text())
APPS = [(a['name'], f"apps/{a['name']}/{a['name']}.c") for a in MANIFEST]
if not APPS:
    raise SystemExit('cannot package an empty apps manifest (min 1)')
if len(APPS) > 16:
    raise SystemExit('too many apps (max 16)')

LAUNCHER_OFF = 0x1100
APPS_START_MIN = 0x1800
ICON_N_OFF = 0x9800
ICON_S_OFF = 0x9A20
META_OFF = 0x9D00
DESC_OFF = 0x9E00
ROWS_OFF = 0x9F00
SAVE_OFF = 0xA000
FONT_SPACING_OFF = 0xB000
TOTAL = 0xB060
API_PTRS_OFF = 0x10C0
ICON_GETTER_OFF = 0xA0
META_GETTER_LIT_OFF = 0x94

def run(cmd, cwd=ROOT):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if r.returncode != 0:
        print('CMD FAILED:', ' '.join(map(str, cmd)))
        print(r.stdout); print(r.stderr)
        raise SystemExit(1)
    return r

def build_c(src, out):
    src_path = str((ROOT / src).resolve())
    out_path = str(Path(out).resolve())
    obj = str(Path(out_path).with_suffix('.o'))
    elf = str(Path(out_path).with_suffix('.elf'))
    run(['arm-linux-gnueabihf-gcc', '-mcpu=cortex-m33+nodsp', '-mthumb',
         '-mfloat-abi=soft', '-Os', '-fPIC', '-msingle-pic-base', '-mpic-register=r9',
         '-ffreestanding', '-nostdlib', '-fno-builtin', '-fno-stack-protector',
         '-fno-zero-initialized-in-bss', '-fno-asynchronous-unwind-tables',
         '-fno-unwind-tables', '-fno-common', '-I', str(API), '-I', str(BUILD),
         '-c', src_path, '-o', obj])
    run(['ld.lld', '-T', str(API / 'app.ld'), '--entry=app_main', '-o', elf, obj])
    run(['llvm-objcopy', '-O', 'binary', elf, out_path])
    rr = run(['llvm-readelf', '-r', obj])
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

def align4(x): return (x + 3) & ~3

def emit_add_imm(out, reg_dst, base, off, tmp='r1'):
    # out: list of asm lines; computes reg_dst = base + off
    lo = off & 0xFFFF; hi = (off >> 16) & 0xFFFF
    out.append(f'    movw    {tmp}, #{lo}')
    if hi:
        out.append(f'    movt    {tmp}, #{hi}')
    out.append(f'    add     {reg_dst}, {base}, {tmp}')

def main():
    BUILD.mkdir(exist_ok=True)
    # Generate apps manifest header for the launcher
    generate(BUILD / 'apps_manifest.h')
    # Launcher
    build_c('evoker/launcher/launcher.c', str(BUILD / 'launcher.bin'))
    launcher_size = (BUILD / 'launcher.bin').stat().st_size
    # Build every manifest app from its C source; missing sources fall back
    # to the placeholder stub so the launcher can still be built.
    app_files = []
    stub = BUILD / 'stub.bin'
    if any(not (ROOT / src).exists() for name, src in APPS):
        build_c('evoker/tools/stub.c', str(stub))
    for name, src in APPS:
        sp = ROOT / src
        path = BUILD / f'{name}.bin'
        if sp.exists():
            build_c(src, str(path))
        else:
            shutil.copy(stub, path)
        app_files.append((name, path))

    # Layout
    apps_start = align4(max(APPS_START_MIN, LAUNCHER_OFF + launcher_size + 0x40))
    cur = apps_start
    app_layout = []
    for name, path in app_files:
        data = path.read_bytes()
        app_layout.append((name, cur, len(data), path))
        cur = align4(cur + len(data))
    global ICON_N_OFF, ICON_S_OFF, META_OFF, DESC_OFF, ROWS_OFF, SAVE_OFF, FONT_SPACING_OFF, TOTAL
    icon_n_size = (EVOKER / 'proto/icon_n.bin').stat().st_size
    icon_s_size = (EVOKER / 'proto/icon_s.bin').stat().st_size
    ICON_N_OFF = align4(cur)
    ICON_S_OFF = align4(ICON_N_OFF + icon_n_size)
    META_OFF = align4(ICON_S_OFF + icon_s_size)
    DESC_OFF = align4(META_OFF + 0xC4)
    ROWS_OFF = align4(DESC_OFF + 0x20)
    SAVE_OFF = align4(ROWS_OFF + 0x100)
    FONT_SPACING_OFF = align4(SAVE_OFF + 0x410)
    BASE_TOTAL = align4(FONT_SPACING_OFF + 0x60)
    PERSIST_OFF = align4(BASE_TOTAL)
    PERSIST_SIZE = 0x4400
    TOTAL = align4(PERSIST_OFF + PERSIST_SIZE)
    print('launcher', launcher_size, 'bytes at', hex(LAUNCHER_OFF))
    for n, o, s, p in app_layout:
        print(f'app {n:10s} {o:#06x}..{o+s:#06x} ({s} bytes)')
    print(f'layout: icons {ICON_N_OFF:#x} meta {META_OFF:#x} rows {ROWS_OFF:#x} persist {PERSIST_OFF:#x} total {TOTAL:#x}')

    # Resident assembly
    runtime = (RUNTIME / 'runtime.S').read_text().replace('.equ APP_COUNT, 8', f'.equ APP_COUNT, {len(MANIFEST)}')
    runtime = runtime.replace('.equ ICON_N_OFF, 0x9800', f'.equ ICON_N_OFF, {ICON_N_OFF:#x}')
    runtime = runtime.replace('.equ ICON_S_OFF, 0x9A20', f'.equ ICON_S_OFF, {ICON_S_OFF:#x}')
    runtime = runtime.replace('.equ SAVE_OFF, 0x0', f'.equ SAVE_OFF, {SAVE_OFF:#x}')
    runtime = runtime.replace('.equ FONT_SPACING_OFF, 0x0', f'.equ FONT_SPACING_OFF, {FONT_SPACING_OFF:#x}')
    runtime = runtime.replace('.equ META_OFF, 0x0', f'.equ META_OFF, {META_OFF:#x}')
    runtime = runtime.replace('.equ DESC_OFF, 0x0', f'.equ DESC_OFF, {DESC_OFF:#x}')
    runtime = runtime.replace('.equ ROWS_OFF, 0x0', f'.equ ROWS_OFF, {ROWS_OFF:#x}')
    runtime = runtime.replace('.equ PERSIST_INSTALL_HOOKS_OFF, 0', f'.equ PERSIST_INSTALL_HOOKS_OFF, {PERSIST_OFF + 0x220:#x}')
    runtime = runtime.replace('.equ PERSIST_API_CHECKPOINT_OFF, 0', f'.equ PERSIST_API_CHECKPOINT_OFF, {PERSIST_OFF + 0x560:#x}')
    runtime = runtime.replace('.equ APP_PTRS_OFF, 0x0', f'.equ APP_PTRS_OFF, {PERSIST_OFF + 0x3F00:#x}')
    runtime = runtime.replace('.equ KEY_DOWN_OFF, 0x0', f'.equ KEY_DOWN_OFF, {PERSIST_OFF + 0x3F40:#x}')
    extra = (RUNTIME / 'runtime_extra.S').read_text()
    extra = extra.replace('@APP_TABLE_WORDS@',
                          '\n'.join(f'    .long {off}' for _, off, _, _ in app_layout))
    runtime = runtime.replace('.include "sdk/runtime_extra.S"', extra)
    runtime = runtime.replace('sdk/font_ce.bin', 'api/font_ce.bin')
    nm_launcher = run(['llvm-nm', '-n', str(BUILD / 'launcher.elf')]).stdout
    mask_off = None
    for line in nm_launcher.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == 'app_mask':
            mask_off = int(parts[0], 16)
    if mask_off is None:
        raise SystemExit('launcher app_mask symbol missing')
    APP_MASK_OFF = LAUNCHER_OFF + mask_off
    lines = [runtime, '']
    lines.append(f'    .org 0x{LAUNCHER_OFF:X}')
    lines.append('launcher_entry:')
    lines.append('    .incbin "evoker/build/launcher.bin"')
    for i, (name, off, size, path) in enumerate(app_layout):
        lines.append(f'    .org 0x{off:X}')
        lines.append(f'app_blob_{i}:')
        lines.append(f'    .incbin "evoker/build/{name}.bin"')
    lines.append(f'    .org 0x{ICON_N_OFF:X}')
    lines.append('icon_normal:')
    lines.append('    .incbin "evoker/proto/icon_n.bin"')
    lines.append(f'    .org 0x{ICON_S_OFF:X}')
    lines.append('icon_selected:')
    lines.append('    .incbin "evoker/proto/icon_s.bin"')
    lines.append(f'    .org 0x{META_OFF:X}')
    lines.append('meta_record:')
    lines.append('    .space 0xC4')
    lines.append(f'    .org 0x{DESC_OFF:X}')
    lines.append('descriptor:')
    lines.append('    .space 0x20')
    lines.append(f'    .org 0x{ROWS_OFF:X}')
    lines.append('rows:')
    lines.append('    .space 0x100')
    lines.append(f'    .org 0x{SAVE_OFF:X}')
    lines.append('save_area:')
    lines.append('    .space 0x410')
    lines.append(f'    .org 0x{FONT_SPACING_OFF:X}')
    lines.append('    .incbin "api/font_ce_spacing.bin"')
    lines.append('    .space 0x1')
    lines.append(f'    .org 0x{PERSIST_OFF:X}')
    lines.append((RUNTIME / 'persistence.S').read_text())
    lines.append(f'    .org 0x{PERSIST_OFF + 0x3F00:X}')
    lines.append('    .p2align 2')
    lines.append('app_ptrs:')
    lines.append('    .space 0x40')
    lines.append(f'    .org 0x{PERSIST_OFF + 0x3F40:X}')
    lines.append('    .p2align 2')
    lines.append((RUNTIME / 'key_down.S').read_text())
    (BUILD / 'resident.S').write_text('\n'.join(lines) + '\n')
    run(['llvm-mc', '--triple=thumbv8m.main-none-eabi', '-mcpu=cortex-m33',
         '-filetype=obj', str(BUILD / 'resident.S'), '-o', str(BUILD / 'resident.o')])
    run(['llvm-objcopy', '-O', 'binary', '--only-section=.text', str(BUILD / 'resident.o'), str(BUILD / 'resident.bin')])
    symtab = run(['llvm-readelf', '-s', str(BUILD / 'resident.o')]).stdout
    def sym_offset(name):
        for line in symtab.splitlines():
            parts = line.split()
            if len(parts) >= 8 and parts[-1] == name:
                return int(parts[1], 16)
        raise SystemExit(f'missing symbol {name} in resident object')
    if sym_offset('persist_install_hooks') != PERSIST_OFF + 0x220:
        raise SystemExit('persist_install_hooks moved; update post_install offset computation')
    if sym_offset('api_checkpoint') != PERSIST_OFF + 0x560:
        raise SystemExit('api_checkpoint moved; update PERSIST_API_CHECKPOINT_OFF in build_all.py')
    rsize = (BUILD / 'resident.bin').stat().st_size
    if rsize > TOTAL:
        raise SystemExit(f'resident size {rsize:#x} exceeds reserved {TOTAL:#x}')
    if rsize < TOTAL:
        with (BUILD / 'resident.bin').open('ab') as f:
            f.write(b'\0' * (TOTAL - rsize))
        rsize = TOTAL

    if '--resident-only' in sys.argv:
        return

    # Stage 1: tiny native allocator/free-previous payload
    out = ['    .syntax unified', '    .thumb', '    .text', '    .global _start', '_start:',
           '    push    {r3-r11, lr}',
           '    adr.w   r4, results',
           '    movw    r1, #0x3FD4', '    movt    r1, #0x200A',
           '    ldr     r0, [r1]',
           '    movw    r1, #0x4B44', '    movt    r1, #0x0053',
           '    cmp     r0, r1', '    beq     no_prev',
           '    ldrh    r1, [r0, #0xE6]',
           '    movw    r2, #0xE0D5', '    cmp     r1, r2', '    bne     no_prev',
           '    movw    r1, #0x4194', '    movt    r1, #0x200A',
           '    ldr     r2, [r1]', '    cbz     r2, no_prev',
           '    ldr     r0, [r2, #0]',
           '    movs    r1, #0xB7', '    cmp     r0, r1', '    bne     no_prev',
           '    ldr     r0, [r2, #12]', '    bic     r0, r0, #1',
           '    movw    r1, #0xE608', '    movt    r1, #0x200E',
           '    cmp     r0, r1', '    blo     no_prev',
           '    movw    r1, #0xDC00', '    movt    r1, #0x2017',
           '    cmp     r0, r1', '    bhs     no_prev',
           '    tst     r0, #3', '    bne     no_prev',
           '    ldr     r1, [r2, #20]',
           '    movw    r0, #0x4F43', '    movt    r0, #0x4556',
           '    cmp     r1, r0', '    bne     no_prev',
           '    ldr     r0, [r2, #24]', '    cbz     r0, no_prev',
           '    movw    r2, #0x3BA4', '    movt    r2, #0x0044', '    orr     r2, r2, #1',
           '    blx     r2',
           'no_prev:',
           '    movs    r0, #1',
           f'    movw    r1, #:lower16:{TOTAL}',
           f'    movt    r1, #:upper16:{TOTAL}',
           '    movw    r3, #0x62D1', '    movt    r3, #0x0044', '    blx     r3',
           '    str     r0, [r4, #0]', '    cbz     r0, si_fail',
           '    movw    r3, #0x38E9', '    movt    r3, #0x0044', '    blx     r3',
           '    str     r0, [r4, #4]',
           'si_fail:',
           '    movs    r0, #1', '    pop     {r3-r11, pc}',
           '    .p2align 2',
           '    .org    0x100', 'results:', '    .space  0x20']
    (BUILD / 'alloc_payload.S').write_text('\n'.join(out) + '\n')
    run(['llvm-mc', '--triple=thumbv8m.main-none-eabi', '-mcpu=cortex-m33',
         '-filetype=obj', str(BUILD / 'alloc_payload.S'), '-o', str(BUILD / 'alloc_payload.o')])
    run(['llvm-objcopy', '-O', 'binary', '--only-section=.text', str(BUILD / 'alloc_payload.o'), str(BUILD / 'alloc_payload.bin')])
    print('alloc payload', (BUILD / 'alloc_payload.bin').stat().st_size, 'bytes')

    # Low-memory chunked installer: compiled MPY modules carry the resident
    # bytes raw (no base64 expansion) and are staged with send-appvar.
    sys.path.insert(0, str(EVOKER / 'tools'))
    import mkdev
    chunk_size = 16000
    nmods = (rsize + chunk_size - 1) // chunk_size
    names = [f'evo{chr(ord("a") + i)}' for i in range(nmods)]
    for old in BUILD.glob('evo[a-z].8xpy2'):
        old.unlink()
    cwd = os.getcwd()
    os.chdir(BUILD)
    mkdev.build_chunked('installtile', str(BUILD / 'resident.bin'),
                        str(BUILD / 'alloc_payload.bin'), names,
                        post_off=0xA20, handle_off=0xFD4, mark_off=0xFD8,
                        alloc_results_off=0x100, chunk_size=chunk_size,
                        app_mask_off=APP_MASK_OFF, app_mask=(1 << len(APPS)) - 1)
    os.chdir(cwd)
    JAILBREAK.mkdir(exist_ok=True)
    for old in JAILBREAK.glob('evo[a-z].8xpy2'):
        old.unlink()
    for mod in names:
        shutil.copy2(BUILD / f'{mod}.8xpy2', JAILBREAK / f'{mod}.8xpy2')
    shutil.copy2(BUILD / 'installtile.py', JAILBREAK / 'installtile.py')
    print('built', len(names), 'payload modules in jailbreak/')

if __name__ == '__main__':
    main()
