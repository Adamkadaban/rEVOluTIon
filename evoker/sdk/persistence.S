@ ---------------------------------------------------------------------------
@ Snapshot-free EVOKER support: title override, archive persistence
@ (EVOSETUP/EVOA..EVOZ + PY2RAM regeneration), uninstall cleanup, and the
@ legacy api_checkpoint no-op stub (fixed at persist_state + 0x560).
@ The Scratch heap snapshot, boot hook, and save trampoline have been removed.
@ ---------------------------------------------------------------------------
persist_state:
    .space  8                       @ [0]: original locale bank ptr; [4]: unused (formerly snapshot armed flag)

@ ---------------------------------------------------------------------------
@ Install a private title table copy so row text ID 0x55D renders "EVOKER"
@ without modifying the shared stock locale table in flash.
@ ---------------------------------------------------------------------------
@ Release 7.1: match one of the seven base pointers in the ROM selector.
@ Do not accept an interior pointer (even an aligned one) as a bank.
    .macro pit_find_bank candidate, cursor, left, tmp, found
    movw    \cursor, #0x9610
    movt    \cursor, #0x0050
    movs    \left, #7
1:
    ldr     \tmp, [\cursor], #4
    cmp     \candidate, \tmp
    beq     \found
    subs    \left, \left, #1
    bne     1b
    .endm

persist_install_title:
    push    {r4-r7}
    movw    r5, #0x4B78
    movt    r5, #0x200A
    ldr     r4, [r5]                @ active locale table pointer
    adr.w   r6, persist_title_table
    cmp     r4, r6
    bne     pit_check_src
    adr.w   r7, persist_state
    ldr     r4, [r7]
pit_check_src:
    pit_find_bank r4, r0, r1, r2, pit_have_src
    movw    r4, #0xF4E4
    movt    r4, #0x004F             @ English stock locale bank
pit_have_src:
    adr.w   r7, persist_state
    str     r4, [r7]                @ remember original table pointer
    mov     r0, r4
    mov     r1, r6
    movw    r6, #(0xD6C / 4)        @ four pointers per transfer, no tail
pit_copy:
    ldmia   r0!, {r2-r4, r7}
    stmia   r1!, {r2-r4, r7}
    subs    r6, r6, #1
    bne     pit_copy
    adr.w   r6, persist_title_table
    adr.w   r0, pi_title
    movw    r1, #0x1574             @ 0x55D * 4
    add     r1, r6, r1
    str     r0, [r1]
    str     r6, [r5]
pit_done:
    pop     {r4-r7}
    bx      lr

@ Archive/directory helpers below operate on class 0x11 (Python AppVar, USB
@ type=15) using 16-bit LE name tokens: A..Z = 0xE800..0xE819, '2' = 0xE403.
@ Remove one archive record by name/class. r0=class, r1=namePtr, r2=nameBytes.
persist_remove_archive:
    push    {r3-r7, lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    movw    r12, #0xA184
    movt    r12, #0x0015
    orr     r12, r12, #1
    blx     r12                     @ 0x15A184(class, namePtr, nameBytes): archive lookup
    cbz     r0, pra_done
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    movs    r3, #0                  @ retire only; no immediate reclaim
    movw    r12, #0x3F8C
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ 0x103F8C(class, namePtr, nameBytes, reclaim): retire footer
pra_done:
    pop     {r3-r7, pc}

@ Remove persistent package copies from the archive.
persist_remove_archive_all:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    movw    r0, #0xE804             @ E
    strh    r0, [sp, #0]
    movw    r0, #0xE815             @ V
    strh    r0, [sp, #2]
    movw    r0, #0xE80E             @ O
    strh    r0, [sp, #4]
    movs    r4, #0
pram_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    movs    r0, #0x11
    mov     r1, sp
    movs    r2, #8
    bl      persist_remove_archive  @ evoa .. evoz
    adds    r4, r4, #1
    cmp     r4, #26
    blo     pram_loop
    @ evpa..evpp: archive-installed EVOKER apps
    movw    r0, #0xE804
    strh    r0, [sp, #0]
    movw    r0, #0xE815
    strh    r0, [sp, #2]
    movw    r0, #0xE80F
    strh    r0, [sp, #4]
    movs    r4, #0
pram2_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    movs    r0, #0x11
    mov     r1, sp
    movs    r2, #8
    bl      persist_remove_archive
    adds    r4, r4, #1
    cmp     r4, #16
    blo     pram2_loop
    movs    r0, #0x11
    adr.w   r1, evosetup_tokens
    movs    r2, #16
    bl      persist_remove_archive
    movs    r0, #0x11
    adr.w   r1, py2ram_tokens
    movs    r2, #12
    bl      persist_remove_archive
    add     sp, sp, #16
    pop     {r3-r7, pc}

@ Copy one RAM class-0x11 variable into a raw archive record.
@ r0 = zero-terminated token name, r1 = name byte length.
persist_copy_ram_to_archive:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    mov     r4, r0
    mov     r5, r1
    mov     r0, r4
    movs    r1, #0x11
    movw    r12, #0xBD3C
    movt    r12, #0x0044
    orr     r12, r12, #1
    blx     r12                     @ 0x44BD3C(nameZ, 0x11): var handle lookup
    cmp     r0, #0
    beq.w   pcra_done
    mov     r6, r0
    mov     r0, r6
    movw    r12, #0x1E3C
    movt    r12, #0x0044
    orr     r12, r12, #1
    blx     r12                     @ 0x441E3C(handle): status byte ptr (bit 0 = archived)
    ldrb    r0, [r0]
    tst     r0, #1
    bne.w   pcra_done               @ already archived
    mov     r0, r6
    movw    r12, #0xFA08
    movt    r12, #0x0043
    orr     r12, r12, #1
    blx     r12                     @ 0x43FA08(handle): borrowed inner object ptr ([+4] = total len)
    cmp     r0, #0
    beq.w   pcra_done
    mov     r7, r0
    ldr     r0, [r7, #4]            @ AppVar total length
    str     r0, [sp, #12]           @ L
    movs    r0, #0x11
    mov     r1, r4
    mov     r2, r5
    bl      persist_remove_archive  @ retire any stale active copy
    movs    r0, #0x11
    mov     r1, r4
    mov     r2, r5
    ldr     r3, [sp, #12]
    movs    r6, #8
    str     r6, [sp, #0]            @ inner offset P = 8
    movs    r6, #1
    str     r6, [sp, #4]            @ allow GC if needed
    movs    r6, #0
    str     r6, [sp, #8]
    movw    r12, #0x39A4
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ 0x1039A4(class, name, len, innerLen, P, gc, info): create record
    movs    r0, #0x11
    mov     r1, r4
    mov     r2, r5
    movs    r3, #0
    adr.w   r6, archive_prefix
    str     r6, [sp, #0]
    movs    r6, #8
    str     r6, [sp, #4]
    movw    r12, #0x4050
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ 0x104050(class, name, len, off, src, n): write 8-byte prefix
    movs    r0, #0x11
    mov     r1, r4
    mov     r2, r5
    movs    r3, #8
    str     r7, [sp, #0]
    ldr     r6, [sp, #12]
    str     r6, [sp, #4]
    movw    r12, #0x4050
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ 0x104050: write inner object body
pcra_done:
    add     sp, sp, #16
    pop     {r3-r7, pc}
    .p2align 2
@ 8-byte archive record header prefix for class-0x11 (Python AppVar) records.
archive_prefix:
    .byte   0x01, 0x00, 0x00, 0x00, 0x01, 0x11, 0x00, 0x00
    .p2align 2

@ Opening the Python File Manager consumes PY2RAM and moves listed variables
@ into RAM. Re-archive staged EVOSETUP and any EVOA..EVOZ RAM variables during
@ post_install so they survive a reboot.
persist_rearchive_ram:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    movw    r0, #0xE804             @ E
    strh    r0, [sp, #0]
    movw    r0, #0xE815             @ V
    strh    r0, [sp, #2]
    movw    r0, #0xE80E             @ O
    strh    r0, [sp, #4]
    movs    r4, #0
prr_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    movs    r0, #0
    strh    r0, [sp, #8]
    mov     r0, sp
    movs    r1, #8
    bl      persist_copy_ram_to_archive
    adds    r4, r4, #1
    cmp     r4, #26
    blo     prr_loop
    adr.w   r0, evosetup_tokens
    movs    r1, #16
    bl      persist_copy_ram_to_archive
    add     sp, sp, #16
    pop     {r3-r7, pc}
    .p2align 2

@ Recreate the archived PY2RAM manifest (consumed when Python File Manager
@ opened) so the next post-reboot Python open stages EVOSETUP/EVOA..EVOZ again.
persist_recreate_py2ram:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    movs    r0, #0x11
    adr.w   r1, py2ram_tokens
    movs    r2, #12
    bl      persist_remove_archive  @ clear any stale active list
    movs    r0, #0x11
    adr.w   r1, py2ram_tokens
    movs    r2, #12
    adr.w   r3, py2ram_inner_len
    ldr     r3, [r3]
    movs    r5, #8
    str     r5, [sp, #0]            @ inner offset P = 8
    movs    r5, #1
    str     r5, [sp, #4]            @ allow GC if needed
    movs    r5, #0
    str     r5, [sp, #8]            @ no info output
    movw    r12, #0x39A4
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ create record
    @ Write the 8-byte archive prefix.
    movs    r0, #0x11
    adr.w   r1, py2ram_tokens
    movs    r2, #12
    movs    r3, #0
    adr.w   r5, py2ram_body
    str     r5, [sp, #0]
    movs    r5, #8
    str     r5, [sp, #4]
    movw    r12, #0x4050
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ write prefix
    @ Write inner Python AppVar body.
    movs    r0, #0x11
    adr.w   r1, py2ram_tokens
    movs    r2, #12
    movs    r3, #8
    adr.w   r5, py2ram_body
    adds    r5, r5, #8
    str     r5, [sp, #0]
    adr.w   r5, py2ram_inner_len
    ldr     r5, [r5]
    str     r5, [sp, #4]
    movw    r12, #0x4050
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12                     @ write inner body
    add     sp, sp, #16
    pop     {r3-r7, pc}

@ Delete one variable by token name/class through the OS directory helper.
@ r0 = zero-terminated token name, r1 = class. Missing entries return quietly.
persist_delete_var:
    push    {r4, lr}
    movs    r2, #1
    movw    r12, #0xF46C
    movt    r12, #0x003B
    orr     r12, r12, #1
    blx     r12                     @ 0x3BF46C(name, class, force=1)
    pop     {r4, pc}

@ Remove EVOSETUP, EVOA..EVOZ, and PY2RAM from RAM and the directory.
persist_delete_ram_vars:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    movw    r0, #0xE804             @ E
    strh    r0, [sp, #0]
    movw    r0, #0xE815             @ V
    strh    r0, [sp, #2]
    movw    r0, #0xE80E             @ O
    strh    r0, [sp, #4]
    movs    r4, #0
pdrv_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    movs    r0, #0
    strh    r0, [sp, #8]
    mov     r0, sp
    movs    r1, #0x11
    bl      persist_delete_var
    adds    r4, r4, #1
    cmp     r4, #26
    blo     pdrv_loop
    adr.w   r0, evosetup_tokens
    movs    r1, #0x11
    bl      persist_delete_var
    adr.w   r0, py2ram_tokens
    movs    r1, #0x11
    bl      persist_delete_var
    add     sp, sp, #16
    pop     {r3-r7, pc}

@ Uninstall: remove legacy private PS marker, save slots, RAM/archive package
@ copies, and restore stock RAM pointers and title table.
persist_uninstall:
    push    {r4, lr}
    movw    r0, #0x0001
    movt    r0, #0x14EF
    movw    r1, #0xC20C
    movt    r1, #0x3108
    movw    r4, #0x1565             @ PS_REMOVE (0x161564 | 1) legacy UID 0x3108C20C_14EF0001
    movt    r4, #0x0016
    blx     r4
    bl      save_ps_remove_all
    bl      persist_delete_ram_vars
    bl      persist_remove_archive_all
    @ Defensive reset of board service table pointer (clears any legacy hook).
    movw    r0, #0x85BC
    movt    r0, #0x0017
    movw    r1, #0xB100
    movt    r1, #0x2009
    str     r0, [r1]
    @ Stock Quick Access row source and empty app-directory slot 0.
    movw    r0, #0x4B44
    movt    r0, #0x0053
    movw    r1, #0x3FD4
    movt    r1, #0x200A
    str     r0, [r1]
    movs    r0, #0
    movw    r1, #0x4194
    movt    r1, #0x200A
    str     r0, [r1]
    movw    r1, #0x40CA
    movt    r1, #0x200A
    strb    r0, [r1]
pu_restore_title:
    movw    r1, #0x4B78
    movt    r1, #0x200A
    ldr     r0, [r1]
    adr.w   r2, persist_title_table
    cmp     r0, r2
    bne     pu_done
    adr.w   r2, persist_state
    ldr     r0, [r2]
    pit_find_bank r0, r2, r3, r4, pu_store_title
    movw    r0, #0xF4E4
    movt    r0, #0x004F
pu_store_title:
    str     r0, [r1]
pu_done:
    pop     {r4, pc}

@ No-op API entry kept at the fixed layout offset used by resident_init.
    .org    persist_state + 0x560
api_checkpoint:
    movs    r0, #0
    bx      lr

    .p2align 2
pi_title:
    .asciz  "EVOKER"
    .p2align 2
evosetup_tokens:
    .hword  0xE804, 0xE815, 0xE80E, 0xE812
    .hword  0xE804, 0xE813, 0xE814, 0xE80F
    .hword  0x0000
py2ram_tokens:
    .hword  0xE80F, 0xE818, 0xE403, 0xE811, 0xE800, 0xE80C
    .hword  0x0000
@ Pre-encoded PY2RAM archive record: 8-byte archive_prefix + 217-byte Python
@ AppVar body listing "#EVOSETUP\r\n" and "#EVOA\r\n".."#EVOZ\r\n\0". The OS
@ ignores missing entries, so one static list works for any installed app subset.
py2ram_inner_len:
    .word   217
py2ram_body:
    .byte 0x01, 0x00, 0x00, 0x00, 0x01, 0x11, 0x00, 0x00, 0x13, 0x01, 0x00, 0x00, 0xD9, 0x00, 0x00, 0x00
    .byte 0x06, 0x00, 0x00, 0x00, 0x50, 0x59, 0x32, 0x52, 0x41, 0x4D, 0x00, 0xC1, 0x00, 0x00, 0x02, 0x23
    .byte 0x45, 0x56, 0x4F, 0x53, 0x45, 0x54, 0x55, 0x50, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x41, 0x0D
    .byte 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x42, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x43, 0x0D, 0x0A, 0x23
    .byte 0x45, 0x56, 0x4F, 0x44, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x45, 0x0D, 0x0A, 0x23, 0x45, 0x56
    .byte 0x4F, 0x46, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x47, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x48
    .byte 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x49, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x4A, 0x0D, 0x0A
    .byte 0x23, 0x45, 0x56, 0x4F, 0x4B, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x4C, 0x0D, 0x0A, 0x23, 0x45
    .byte 0x56, 0x4F, 0x4D, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x4E, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F
    .byte 0x4F, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x50, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x51, 0x0D
    .byte 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x52, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x53, 0x0D, 0x0A, 0x23
    .byte 0x45, 0x56, 0x4F, 0x54, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x55, 0x0D, 0x0A, 0x23, 0x45, 0x56
    .byte 0x4F, 0x56, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x57, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x58
    .byte 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x59, 0x0D, 0x0A, 0x23, 0x45, 0x56, 0x4F, 0x5A, 0x0D, 0x0A
    .byte 0x00
    .p2align 2
persist_title_table:
    .space  0x35B0
