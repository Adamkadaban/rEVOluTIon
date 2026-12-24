@ ---------------------------------------------------------------------------
@ Snapshot-free EVOKER support: title override, archive persistence
@ (EVOSETUP/EVOA..EVOZ + PY2RAM regeneration), uninstall cleanup, and the
@ legacy api_checkpoint no-op stub (fixed at persist_state + 0x560).
@ The Scratch heap snapshot, boot hook, and save trampoline have been removed.
@ ---------------------------------------------------------------------------
persist_state:
    .space  8                       @ [0]: original locale bank ptr; [4]: unused (formerly snapshot armed flag)

@ ---------------------------------------------------------------------------
@ Install a private title table copy so the home-title row renders "EVOKER"
@ without modifying the shared stock locale table in flash.
@ ---------------------------------------------------------------------------
@ Find one of the seven base pointers in the ROM locale selector.
@ r0 = candidate -> r0 = candidate if found, else 0. Preserves r1.
persist_find_bank:
    push    {r4-r6, lr}
    mov     r4, r0
    movs     r12, #21              @ FW_IDX_LOCALE_SEL
    bl      fw_get_slot
    movs    r5, #7
pfb_loop:
    ldr     r6, [r0], #4
    cmp     r4, r6
    beq     pfb_found
    subs    r5, r5, #1
    bne     pfb_loop
    movs    r4, #0
pfb_found:
    mov     r0, r4
    pop     {r4-r6, pc}

@ Restore the stock locale pointer if it was redirected to a resident table.
persist_restore_stock_locale:
    push    {r4, lr}
    movs    r12, #20              @ FW_IDX_LOCALE_PTR
    bl      fw_get_slot
    mov     r4, r0
    ldr     r0, [r4]
    bl      persist_find_bank
    cbnz    r0, prsl_done
    movs    r12, #22              @ FW_IDX_LOCALE_EN
    bl      fw_get_slot
    str     r0, [r4]
prsl_done:
    pop     {r4, pc}

persist_install_title:
    push    {r3-r7, lr}
    movs     r12, #20              @ FW_IDX_LOCALE_PTR
    bl      fw_get_slot
    mov     r5, r0                @ locale pointer cell
    ldr     r4, [r5]              @ active locale table pointer
    adr.w   r6, persist_title_table
    cmp     r4, r6
    bne     pit_check_src
    adr.w   r7, persist_state
    ldr     r4, [r7]
pit_check_src:
    mov     r0, r4
    bl      persist_find_bank
    cbnz    r0, pit_got_src
    movs     r12, #22              @ FW_IDX_LOCALE_EN
    bl      fw_get_slot           @ English stock locale bank
pit_got_src:
    mov     r4, r0
    adr.w   r7, persist_state
    str     r4, [r7]              @ remember original table pointer
    adr.w   r6, persist_title_table
    mov     r0, r4
    mov     r1, r6
    movs    r12, #36              @ FW_IDX_LOCALE_BYTES
    bl      fw_get_slot
    lsrs    r6, r0, #2            @ word count; both stock banks are word-aligned
    mov     r0, r4
pit_copy:
    ldr     r2, [r0], #4
    str     r2, [r1], #4
    subs    r6, r6, #1
    bne     pit_copy
    adr.w   r6, persist_title_table
    movs    r12, #31              @ FW_IDX_HOME_TITLE_ID
    bl      fw_get_slot
    lsls    r1, r0, #2
    add     r1, r6, r1
    adr.w   r0, pi_title
    str     r0, [r1]
    str     r6, [r5]
    pop.w   {r3-r7, pc}

@ Archive/directory helpers below operate on the profile's module class
@ (0x11 on 7.0, 0x12 on 7.1) using 16-bit LE name tokens:
@ A..Z = 0xE800..0xE819, '2' = 0xE403.
@ Remove one archive record by name/class. r0=class, r1=namePtr, r2=nameBytes.
persist_remove_archive:
    push    {r3-r7, lr}
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    bl      fw_call_archive_lookup
    cbz     r0, pra_done
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    movs    r3, #0                  @ retire only; no immediate reclaim
    bl      fw_call_archive_retire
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
    movs     r12, #34              @ FW_IDX_MODULE_CLASS
    bl      fw_get_slot
    mov     r5, r0                @ module class (0x11 on 7.0, 0x12 on 7.1)
    movs    r4, #0
pram_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    movs    r0, #0x11
    mov     r1, sp
    movs    r2, #8
    bl      persist_remove_archive  @ evoa .. evoz, legacy class
    adds    r4, r4, #1
    cmp     r4, #26
    blo     pram_loop
    cmp     r5, #0x11
    beq     pram_mods_done
    movs    r4, #0
pram_mod_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    mov     r0, r5
    mov     r1, sp
    movs    r2, #8
    bl      persist_remove_archive  @ evoa .. evoz, build module class
    adds    r4, r4, #1
    cmp     r4, #26
    blo     pram_mod_loop
pram_mods_done:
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

@ Copy one RAM variable into a raw archive record.
@ r0 = zero-terminated token name, r1 = name byte length, r2 = class.
persist_copy_ram_to_archive:
    push    {r4-r8, lr}
    sub     sp, sp, #16
    mov     r4, r0
    mov     r5, r1
    mov     r8, r2
    mov     r0, r4
    mov     r1, r8
    bl      fw_call_var_lookup       @ var handle lookup
    cmp     r0, #0
    beq.w   pcra_done
    mov     r6, r0
    mov     r0, r6
    bl      fw_call_var_status       @ status byte ptr (bit 0 = archived)
    ldrb    r0, [r0]
    tst     r0, #1
    bne.w   pcra_done               @ already archived
    mov     r0, r6
    bl      fw_call_var_value        @ borrowed inner object ptr ([+4] = total len)
    cmp     r0, #0
    beq.w   pcra_done
    mov     r7, r0
    ldr     r0, [r7, #4]            @ AppVar total length
    str     r0, [sp, #12]           @ L
    mov     r0, r8
    mov     r1, r4
    mov     r2, r5
    bl      persist_remove_archive  @ retire any stale active copy
    mov     r0, r8
    mov     r1, r4
    mov     r2, r5
    ldr     r3, [sp, #12]
    movs    r6, #8
    str     r6, [sp, #0]            @ inner offset P = 8
    movs    r6, #1
    str     r6, [sp, #4]            @ allow GC if needed
    movs    r6, #0
    str     r6, [sp, #8]
    bl      fw_call_archive_create
    adr.w   r6, archive_prefix
    strb    r8, [r6, #5]            @ class byte in the 8-byte prefix
    mov     r0, r8
    mov     r1, r4
    mov     r2, r5
    movs    r3, #0
    str     r6, [sp, #0]
    movs    r6, #8
    str     r6, [sp, #4]
    bl      fw_call_archive_write    @ write 8-byte prefix
    mov     r0, r8
    mov     r1, r4
    mov     r2, r5
    movs    r3, #8
    str     r7, [sp, #0]
    ldr     r6, [sp, #12]
    str     r6, [sp, #4]
    bl      fw_call_archive_write    @ write inner object body
pcra_done:
    add     sp, sp, #16
    pop     {r4-r8, pc}
    .p2align 2
@ 8-byte archive record header prefix template for Python AppVar records;
@ byte 5 (class) is patched dynamically to the profile's module class.
archive_prefix:
    .byte   0x01, 0x00, 0x00, 0x00, 0x01, 0x11, 0x00, 0x00
    .p2align 2

@ Opening the Python File Manager consumes PY2RAM and moves listed variables
@ into RAM. Re-archive staged EVOSETUP and any EVOA..EVOZ RAM variables during
@ post_install so they survive a reboot.
persist_rearchive_ram:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    movs     r12, #34              @ FW_IDX_MODULE_CLASS
    bl      fw_get_slot
    mov     r5, r0                @ module class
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
    mov     r2, r5
    bl      persist_copy_ram_to_archive
    adds    r4, r4, #1
    cmp     r4, #26
    blo     prr_loop
    adr.w   r0, evosetup_tokens
    movs    r1, #16
    movs    r2, #0x11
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
    bl      fw_call_archive_create   @ create record
    @ Write the 8-byte archive prefix.
    movs    r0, #0x11
    adr.w   r1, py2ram_tokens
    movs    r2, #12
    movs    r3, #0
    adr.w   r5, py2ram_body
    str     r5, [sp, #0]
    movs    r5, #8
    str     r5, [sp, #4]
    bl      fw_call_archive_write    @ write prefix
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
    bl      fw_call_archive_write    @ write inner body
    add     sp, sp, #16
    pop     {r3-r7, pc}

@ Keep the allocated-handle count one below the handle-table capacity so that
@ freeing handles during uninstall does not trigger a downward-heap compaction.
@ Small main-heap blocks allocated here are intentionally left until reboot.
.equ HEAP_STRUCT, 0x2009B214
persist_handle_guard:
    push    {r4-r6, lr}
    movw    r4, #:lower16:HEAP_STRUCT
    movt    r4, #:upper16:HEAP_STRUCT
phg_loop:
    ldr     r5, [r4, #0x24]
    ldr     r6, [r4, #0x28]
    subs    r5, r5, r6
    lsrs    r5, r5, #2
    subs    r5, r5, #1
    ldr     r6, [r4, #0x38]
    cmp     r6, r5
    bge     phg_done
    movs    r0, #1
    movs    r1, #16
    bl      fw_call_alloc
    cbz     r0, phg_done
    b       phg_loop
phg_done:
    pop     {r4-r6, pc}

@ Delete one variable by token name/class through the OS directory helper.
@ r0 = zero-terminated token name, r1 = class. Missing entries return quietly.
@ The OS shrinks its variable table by 4 bytes per deletion, which compacts the
@ downward heap and moves the executing resident. Temporarily shrink the table
@ block's heap size header to match the requested post-delete size so the
@ realloc is a no-op, then restore the original header. The table global is
@ 0x2009B250 on every supported OS build.
.equ VAR_TABLE_GLOBAL, 0x2009B250
persist_delete_var:
    push    {r4-r8, lr}
    mov     r7, r0
    mov     r8, r1
    bl      persist_handle_guard
    mov     r0, r7
    mov     r1, r8
    movw    r4, #:lower16:VAR_TABLE_GLOBAL
    movt    r4, #:upper16:VAR_TABLE_GLOBAL
    ldr     r4, [r4]
    ldr     r4, [r4]          @ variable table data (heap block data start)
    ldr     r5, [r4, #-8]     @ original heap block size (words)
    ldr     r6, [r4, #4]      @ table size field (bytes)
    lsrs    r6, r6, #2
    adds    r6, r6, #1        @ new block size words for size-4
    str     r6, [r4, #-8]
    movs    r2, #1
    bl      fw_call_var_delete
    str     r5, [r4, #-8]     @ restore original heap block size
    bl      persist_handle_guard
    pop     {r4-r8, pc}

@ Remove EVOSETUP, EVOA..EVOZ, and PY2RAM from RAM and the directory.
persist_delete_ram_vars:
    push    {r3-r7, lr}
    sub     sp, sp, #16
    movs     r12, #34              @ FW_IDX_MODULE_CLASS
    bl      fw_get_slot
    mov     r5, r0                @ module class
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
    mov     r1, r5
    bl      persist_delete_var
    adds    r4, r4, #1
    cmp     r4, #26
    blo     pdrv_loop
    cmp     r5, #0x11
    beq     pdrv_mods_done
    movs    r4, #0
pdrv_legacy_loop:
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    mov     r0, sp
    movs    r1, #0x11
    bl      persist_delete_var
    adds    r4, r4, #1
    cmp     r4, #26
    blo     pdrv_legacy_loop
pdrv_mods_done:
    adr.w   r0, evosetup_tokens
    movs    r1, #0x11
    bl      persist_delete_var
    adr.w   r0, py2ram_tokens
    movs    r1, #0x11
    bl      persist_delete_var
    bl      persist_handle_guard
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
    bl      fw_call_ps_remove        @ legacy UID 0x3108C20C_14EF0001
    bl      save_ps_remove_all
    bl      persist_delete_ram_vars
    bl      persist_remove_archive_all
    @ Defensive reset of board service table pointer (clears any legacy hook).
    movs     r12, #28              @ FW_IDX_STOCK_BOARD
    bl      fw_get_slot
    mov     r3, r0
    movs     r12, #19              @ FW_IDX_BOARD_CELL
    bl      fw_get_slot
    str     r3, [r0]
    @ Stock Quick Access row source and empty app-directory slot 0.
    movs     r12, #24              @ FW_IDX_STOCK_ROWS
    bl      fw_get_slot
    mov     r3, r0
    movs     r12, #23              @ FW_IDX_ROW_SOURCE
    bl      fw_get_slot
    str     r3, [r0]
    movs     r12, #26              @ FW_IDX_APP_DIR
    bl      fw_get_slot
    movs    r1, #0
    str     r1, [r0]
    movs     r12, #25              @ FW_IDX_REBUILD_FLAG
    bl      fw_get_slot
    movs    r1, #0
    strb    r1, [r0]
pu_restore_title:
    bl      persist_restore_stock_locale
    bl      persist_handle_guard
    bl      backbuf_refresh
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
    .space  0x3868
