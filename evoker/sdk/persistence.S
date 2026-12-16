@ ---------------------------------------------------------------------------
@ EVOKER persistence support: boot callback, save trampoline, checkpoint.
@ This block lives at the end of the resident allocation.  It is copied into
@ the OS heap arena and therefore restored with the resident on startup.
@ Layout relative to the block start:
@   0x000 fake_desc (16)
@   0x010 table_copy (128 words)
@   0x210 persist_mode_obj (4), persist_orig45 (4), persist_state (8)
@   0x220 persist_install_hooks (fixed entry point used by post_install)
@ ---------------------------------------------------------------------------
fake_desc:
    .word   0x00585A67          @ name pointer "QuickAccessHS"
    .word   0x0000EC08          @ benign mode code
    .word   0x00000000          @ callback filled at install
    .word   0x08FF0101          @ flags from stock QuickAccess record
table_copy:
    .space  0x200               @ 128 board service pointers
persist_mode_obj:
    .space  4
persist_orig45:
    .space  4
persist_state:
    .space  8

@ ---------------------------------------------------------------------------
@ Install/refresh fake descriptor, cached mode object, board table copy and
@ the API checkpoint entry.  Called from post_install and boot_hook.
@ ---------------------------------------------------------------------------
persist_install_hooks:
    push    {r3-r11, lr}
    sub     sp, sp, #8

    adr.w   r6, persist_install_hooks
    movw    r1, #:lower16:PERSIST_INSTALL_HOOKS_OFF
    movt    r1, #:upper16:PERSIST_INSTALL_HOOKS_OFF
    sub     r6, r6, r1
    adr.w   r4, fake_desc
    adr.w   r0, boot_hook
    orr     r0, r0, #1
    str     r0, [r4, #8]

    @ api_table[108] = api_checkpoint | 1 (post_install writes once; resident_init
    @ only refreshes offsets 4..104 on each app entry).
    adr.w   r0, api_checkpoint
    orr     r0, r0, #1
    movw    r1, #0xF6C
    add     r1, r6, r1
    str     r0, [r1]

    @ Resolve the named UI mode-state object via the bound handle cell.
    movw    r5, #0x3320
    movt    r5, #0x200E
    adr.w   r7, persist_mode_obj
    ldr     r0, [r5]
    cbz     r0, pih_no_mode
    ldr     r1, [r0]
    cbz     r1, pih_no_mode
    movw    r2, #0x0000
    movt    r2, #0x2000
    cmp     r1, r2
    blo     pih_no_mode
    movw    r2, #0xDBC8
    movt    r2, #0x2017             @ last start of 0x38-byte payload
    cmp     r1, r2
    bhi     pih_no_mode
    str     r1, [r7]
pih_no_mode:

    @ Copy stock/valid board dispatch table into the resident, replace slot 45.
    movw    r5, #0xB100
    movt    r5, #0x2009
    ldr     r0, [r5]
    movw    r1, #0x0000
    movt    r1, #0x0010
    cmp     r0, r1
    blo     pih_src_stock
    movw    r1, #0x0000
    movt    r1, #0x0100
    cmp     r0, r1
    blo     pih_src_ok
pih_src_stock:
    movw    r0, #0x85BC
    movt    r0, #0x0017
pih_src_ok:
    adr.w   r7, persist_orig45
    ldr     r1, [r0, #0xB4]
    str     r1, [r7]
    adr.w   r4, table_copy
    movs    r2, #128
pih_copy:
    ldr     r1, [r0], #4
    str     r1, [r4], #4
    subs    r2, r2, #1
    bne     pih_copy
    adr.w   r4, table_copy
    adr.w   r1, save_trampoline
    orr     r1, r1, #1
    str     r1, [r4, #0xB4]
    str     r4, [r5]

    add     sp, sp, #8
    pop     {r3-r11, pc}

@ ---------------------------------------------------------------------------
@ Arm the mode object so the next boot calls boot_hook before the UI runs.
@ ---------------------------------------------------------------------------
persist_arm:
    push    {r4, lr}
    @ Resolve the live mode-state payload fresh from the bound handle.
    movw    r4, #0x3320
    movt    r4, #0x200E
    ldr     r0, [r4]
    cbz     r0, pa_done
    ldr     r1, [r0]
    cbz     r1, pa_done
    movw    r2, #0x0000
    movt    r2, #0x2000
    cmp     r1, r2
    blo     pa_done
    movw    r2, #0xDBC8
    movt    r2, #0x2017             @ last start of 0x38-byte payload
    cmp     r1, r2
    bhi     pa_done
    adr.w   r0, persist_mode_obj
    str     r1, [r0]
    adr.w   r2, fake_desc
    str     r2, [r1, #4]
    movs    r2, #0
    strb    r2, [r1, #1]
    strh    r2, [r1, #0x2c]
    movw    r2, #0xA3BC
    movt    r2, #0x0053
    str     r2, [r1, #8]
    str     r2, [r1, #12]
    str     r2, [r1, #16]
    str     r2, [r1, #20]
    str     r2, [r1, #24]
    str     r2, [r1, #28]
    str     r2, [r1, #32]
    movw    r2, #0x973C
    movt    r2, #0x0053
    str     r2, [r1, #0x28]
pa_done:
    pop     {r4, pc}

@ ---------------------------------------------------------------------------
@ Boot callback invoked as a mode descriptor event.  Re-apply the runtime
@ registration pointers and install the save trampoline.
@ ---------------------------------------------------------------------------
boot_hook:
    push    {r3-r11, lr}
    sub     sp, sp, #8
    mov     r8, r0
    mov     r9, r1
    mov     r10, r2
    @ Re-apply the runtime registration, locale override and grid pointers.
    @ These copy a few KiB in RAM and are cheap enough to refresh on every
    @ Quick Access mode entry, including returns from the launcher.
    bl      persist_install_hooks
    bl      persist_install_title
    @ patch static Quick Access row source, app descriptor and rebuild flag
    adr.w   r6, persist_install_hooks
    movw    r1, #:lower16:PERSIST_INSTALL_HOOKS_OFF
    movt    r1, #:upper16:PERSIST_INSTALL_HOOKS_OFF
    sub     r6, r6, r1
    movw    r1, #:lower16:ROWS_OFF
    movt    r1, #:upper16:ROWS_OFF
    add     r0, r6, r1
    movw    r1, #0x3FD4
    movt    r1, #0x200A
    str     r0, [r1]
    movw    r1, #:lower16:DESC_OFF
    movt    r1, #:upper16:DESC_OFF
    add     r0, r6, r1
    movw    r1, #0x4194
    movt    r1, #0x200A
    str     r0, [r1]
    movw    r1, #0x40CA
    movt    r1, #0x200A
    movs    r0, #0
    strb    r0, [r1]
    @ chain to the stock QuickAccess callback with original arguments
    mov     r0, r8
    mov     r1, r9
    mov     r2, r10
    movw    r3, #0xA121
    movt    r3, #0x0047
    blx     r3
    mov     r4, r0
    bl      persist_arm
    @ The snapshot is one-use: restore consumes it. Every full save stores
    @ armed=0, and callers set armed=1 in live RAM only after a successful
    @ save. Thus a restored boot sees 0 and re-arms once; later Quick Access
    @ callbacks in the same session skip the flash write entirely.
    adr.w   r7, persist_state
    ldr     r0, [r7, #4]
    cmp     r0, #1
    bne     bh_rearm
    b       bh_ready
bh_rearm:
    bl      persist_rearm_snapshot
bh_ready:
    mov     r0, r4
    add     sp, sp, #8
    pop.w   {r3-r11, pc}

@ ---------------------------------------------------------------------------
@ Board slot-45 trampoline: receive the OS's three-pair save descriptor in r0,
@ arm the mode object, then tail-call the original heap-save handler.
@ ---------------------------------------------------------------------------
save_trampoline:
    push    {r4, lr}
    mov     r4, r0
    bl      persist_arm
    bl      persist_save_helpers
    mov     r0, r4
    pop     {r4, lr}
    movw    r3, #0x9E19
    movt    r3, #0x0010
    bx      r3

@ ---------------------------------------------------------------------------
@ Save a heap checkpoint immediately (normal OS helpers, no hibernate path).
@ ---------------------------------------------------------------------------
persist_checkpoint:
    push    {r3-r11, lr}
    sub     sp, sp, #8

    @ Release the backbuffer allocation so it is not pinned in the snapshot.
    bl      backbuf_release
    bl      persist_arm
    bl      persist_save_helpers
    cbnz    r0, pc_fail
    adr.w   r7, persist_state
    movs    r0, #1
    str     r0, [r7, #4]
    movs    r0, #0
    b       pc_done
pc_fail:
    movs    r0, #1
pc_done:
    add     sp, sp, #8
    pop     {r3-r11, pc}

@ Write the PS small records, the Scratch heap arena and the board Data window.
@ Caller must have armed the mode object first (and release any backbuffer).
persist_save_helpers:
    push    {r3-r11, lr}
    sub     sp, sp, #16

    @ The saved snapshot must always contain armed=0 so a restore re-arms it.
    adr.w   r7, persist_state
    movs    r0, #0
    str     r0, [r7, #4]

    @ PS object 0: (0x14ec0001, 0x3108c20c, len 0x40, addr 0x2009b214)
    movs    r0, #0
    str     r0, [sp]
    movw    r0, #0x0001
    movt    r0, #0x14EC
    movw    r1, #0xC20C
    movt    r1, #0x3108
    movw    r2, #0x0040
    movw    r3, #0xB214
    movt    r3, #0x2009
    movw    r4, #0x15B8
    movt    r4, #0x0016
    orr     r4, r4, #1
    blx     r4
    cmp     r0, #0
    bne     psh_fail

    @ PS object 1: (0x14ec0002, 0x3108c20c, len 0x14, addr 0x2009b200)
    movs    r0, #0
    str     r0, [sp]
    movw    r0, #0x0002
    movt    r0, #0x14EC
    movw    r1, #0xC20C
    movt    r1, #0x3108
    movw    r2, #0x0014
    movw    r3, #0xB200
    movt    r3, #0x2009
    movw    r4, #0x15B8
    movt    r4, #0x0016
    orr     r4, r4, #1
    blx     r4
    cmp     r0, #0
    bne     psh_fail

    @ scratch clear + append arena snapshot slot 0
    movw    r4, #0x6524
    movt    r4, #0x0011
    orr     r4, r4, #1
    blx     r4
    cmp     r0, #0
    bne     psh_fail
    movs    r0, #0
    movw    r1, #0xE608
    movt    r1, #0x200E
    movw    r2, #0xF5F8
    movt    r2, #0x0008
    movw    r4, #0x6600
    movt    r4, #0x0011
    orr     r4, r4, #1
    blx     r4
    cmp     r0, #0
    bne     psh_fail

    @ Data window clear + save
    movw    r4, #0x7098
    movt    r4, #0x0010
    orr     r4, r4, #1
    blx     r4
    cmp     r0, #0
    bne     psh_fail
    movw    r4, #0x711C
    movt    r4, #0x0010
    orr     r4, r4, #1
    blx     r4
    cmp     r0, #0
    bne     psh_fail

    movs    r0, #0
    add     sp, sp, #16
    pop     {r3-r11, pc}
psh_fail:
    movs    r0, #1
    add     sp, sp, #16
    pop     {r3-r11, pc}
    .org    fake_desc + 0x560     @ fixed public entry checked by build_all.py
api_checkpoint:
    push    {r4, lr}
    bl      persist_checkpoint
    movs    r0, #0
    pop     {r4, pc}

@ Return 1 if the resident is already armed this session, else create an
@ initial snapshot from the current (launcher) context.
persist_ensure_checkpoint:
    adr.w   r7, persist_state
    ldr     r0, [r7, #4]
    cmp     r0, #1
    bne     pec_save
    movs    r0, #1
    bx      lr
pec_save:
    push    {r4, lr}
    bl      persist_checkpoint_quiet
    movs    r0, #0
    pop     {r4, pc}

@ ---------------------------------------------------------------------------
@ Re-arm a consumed boot snapshot: a full save is required because the OS
@ restore removes the Scratch-owned metadata record. The saved image stores
@ armed=0; this session marks armed=1 only after the save completes.
@ ---------------------------------------------------------------------------
persist_rearm_snapshot:
    push    {r4, lr}
    bl      persist_save_helpers
    cbnz    r0, prs_done
    adr.w   r4, persist_state
    movs    r0, #1
    str     r0, [r4, #4]
prs_done:
    pop     {r4, pc}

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
    @ The active pointer already names our copy. Rebuild it from the saved
    @ stock source instead of preserving any stale/corrupted entries.
    adr.w   r7, persist_state
    ldr     r4, [r7]
pit_check_src:
    pit_find_bank r4, r0, r1, r2, pit_have_src
    @ Preserve the existing fallback on install: an unknown RAM address may
    @ be a previous resident that the updater has already released.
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

@ ---------------------------------------------------------------------------
@ Uninstall: erase the persistent snapshot, remove our private PS record and
@ restore the stock RAM pointers so the next boot is completely stock.
@ ---------------------------------------------------------------------------
persist_uninstall:
    push    {r4, lr}
    adr.w   r4, persist_state
    movs    r0, #0
    str     r0, [r4, #4]
    movw    r4, #0x6525             @ Scratch clear (0x116524 | 1)
    movt    r4, #0x0011
    blx     r4
    movw    r4, #0x7099             @ Data clear (0x107098 | 1)
    movt    r4, #0x0010
    blx     r4
    movw    r0, #0x0001
    movt    r0, #0x14EF
    movw    r1, #0xC20C
    movt    r1, #0x3108
    movw    r4, #0x1565             @ PS remove (0x161564 | 1)
    movt    r4, #0x0016
    blx     r4
    @ Stock board service table pointer.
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
    @ Restore only if this instance still owns the locale cell.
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

@ ---------------------------------------------------------------------------
@ Save an initial snapshot from the launcher, then restore the live mode
@ object so the current UI session is not disturbed. The 56-byte backup lives
@ on the stack, outside the resident snapshot; invalid mode objects skip the
@ save instead of risking corruption.
@ ---------------------------------------------------------------------------
persist_checkpoint_quiet:
    push    {r4-r6, lr}
    sub     sp, sp, #0x38
    movw    r4, #0x3320
    movt    r4, #0x200E
    ldr     r0, [r4]
    cbz     r0, pcq_invalid
    movw    r2, #0x0000
    movt    r2, #0x2000
    cmp     r0, r2
    blo     pcq_invalid
    movw    r2, #0xDBFC
    movt    r2, #0x2017
    cmp     r0, r2
    bhi     pcq_invalid
    ldr     r5, [r0]
    cbz     r5, pcq_invalid
    movw    r6, #0x0000
    movt    r6, #0x2000
    cmp     r5, r6
    blo     pcq_invalid
    movw    r6, #0xDBC8
    movt    r6, #0x2017             @ last start of 0x38-byte payload
    cmp     r5, r6
    bhi     pcq_invalid
    mov     r6, sp
    mov     r0, r5
    mov     r1, r6
    movs    r2, #0x0E
pcq_in:
    ldr     r3, [r0], #4
    str     r3, [r1], #4
    subs    r2, r2, #1
    bne     pcq_in
    bl      backbuf_release
    bl      persist_arm
    bl      persist_save_helpers
    mov     r4, r0                @ preserve save status across mode restore
    mov     r0, r6                @ backup -> live, not live -> backup again
    mov     r1, r5
    movs    r2, #0x0E
pcq_out:
    ldr     r3, [r0], #4
    str     r3, [r1], #4
    subs    r2, r2, #1
    bne     pcq_out
    cbnz    r4, pcq_save_failed
    adr.w   r4, persist_state
    movs    r0, #1
    str     r0, [r4, #4]
    movs    r0, #0
    b       pcq_done
pcq_save_failed:
    movs    r0, #1
    b       pcq_done
pcq_invalid:
    movs    r0, #0
    mvns    r0, r0
pcq_done:
    add     sp, sp, #0x38
    pop     {r4-r6, pc}

@ ---------------------------------------------------------------------------
@ Persistent data appended after the code.
@ ---------------------------------------------------------------------------
    .p2align 2
pi_title:
    .asciz  "EVOKER"
    .p2align 2
persist_snap_record:
    .space  0x28
    .p2align 2
persist_title_table:
    .space  0x35B0
