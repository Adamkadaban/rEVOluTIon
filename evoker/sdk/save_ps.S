@ save slots: 4 * (4-byte length + 256 data) cached at rt_save_area.
@ Each slot is stored in a Protected Storage object in flash. The cache is
@ reloaded from PS on each EVOKER session so stale RAM data is not authoritative.
@ Keep these offsets in sync with runtime.S and evopack.py.
.equ SAVE_PS_OFF, 0x6980
.equ RT_SAVE_AREA_OFF, 0xFCC
.equ RT_SAVE_LOADED_OFF, 0xFEC
@ 64-bit PS UIDs: high="RVO1", low="SAV\0" + (slot + 1) -> slots 0..3 use SAV\x01..SAV\x04.
.equ PS_UID_LOW, 0x53415600
.equ PS_UID_HIGH, 0x52564F31

.macro get_resident_base reg, tmp
    adr.w   \reg, save_ps_block
    movw    \tmp, #:lower16:SAVE_PS_OFF
    movt    \tmp, #:upper16:SAVE_PS_OFF
    sub     \reg, \reg, \tmp
.endm

@ Fixed 8-byte trampoline slots referenced by runtime.S and verified by build_all.py.
    .p2align 2
save_ps_block:
api_save_size_tramp:
    b       api_save_size
    .org    save_ps_block + 0x08
api_save_write_tramp:
    b       api_save_write
    .org    save_ps_block + 0x10
api_save_read_tramp:
    b       api_save_read
    .org    save_ps_block + 0x18

@ Resolve slot to a cached slot record in r0.
save_lookup:
    cmp     r0, #4
    bhs     ss_zero
    get_resident_base r12, r3
    movw    r3, #:lower16:RT_SAVE_AREA_OFF
    movt    r3, #:upper16:RT_SAVE_AREA_OFF
    add     r3, r12, r3
    ldr     r3, [r3]
    cbz     r3, ss_zero
    movw    r12, #0x0104
    mla     r0, r0, r12, r3
    bx      lr
ss_zero:
    movs    r0, #0
    bx      lr

@ r0 = slot index. Load the slot cache from PS once per session.
@ Returns 0 on success or -1 on error.
save_ensure_slot:
    push    {r3-r7, lr}
    mov     r4, r0
    cmp     r4, #4
    bhs     ses_err
    get_resident_base r6, r5
    movw    r5, #:lower16:RT_SAVE_LOADED_OFF
    movt    r5, #:upper16:RT_SAVE_LOADED_OFF
    add     r7, r6, r5            @ rt_save_loaded address
    ldr     r1, [r7]
    movs    r0, #1
    lsls    r0, r0, r4
    tst     r1, r0
    bne     ses_ok
    mov     r0, r4
    bl      save_lookup
    cbz     r0, ses_err
    mov     r5, r0                @ slot cache pointer
    sub     sp, sp, #8
    adds    r0, r5, #4
    str     r0, [sp]              @ dst
    add     r0, sp, #4
    str     r0, [sp, #4]          @ actual
    movw    r0, #:lower16:PS_UID_LOW
    movt    r0, #:upper16:PS_UID_LOW
    adds    r0, r0, r4
    adds    r0, r0, #1            @ UID low word
    movw    r1, #:lower16:PS_UID_HIGH
    movt    r1, #:upper16:PS_UID_HIGH
    movs    r2, #0                @ offset
    movs    r3, #256              @ capacity
    movw    r12, #0x14F4
    movt    r12, #0x0016
    orr     r12, r12, #1
    blx     r12                   @ PS_GET(uid_lo, uid_hi, off, cap, &dst, &actual)
    ldr     r1, [sp, #4]
    add     sp, sp, #8
    cmp     r0, #0
    bne     ses_absent
    cmp     r1, #256
    bhi     ses_err
    str     r1, [r5]
    b       ses_mark
ses_absent:
    cmn     r0, #140              @ PSA_ERROR_DOES_NOT_EXIST (-140): empty slot
    bne     ses_err
    movs    r1, #0
    str     r1, [r5]
ses_mark:
    ldr     r1, [r7]
    movs    r0, #1
    lsls    r0, r0, r4
    orrs    r1, r1, r0
    str     r1, [r7]
ses_ok:
    movs    r0, #0
    pop     {r3-r7, pc}
ses_err:
    movs    r0, #0
    subs    r0, r0, #1
    pop     {r3-r7, pc}

api_save_size:
    push    {r4, lr}
    mov     r4, r0
    cmp     r4, #4
    bhs     ss_empty
    mov     r0, r4
    bl      save_ensure_slot
    cbnz    r0, ss_empty
    mov     r0, r4
    bl      save_lookup
    cbz     r0, ss_empty
    ldr     r0, [r0]
    cmp     r0, #256
    bls     ss_ret
ss_empty:
    movs    r0, #0
ss_ret:
    pop     {r4, pc}

api_save_write:
    push    {r3-r7, lr}
    mov     r4, r0                @ slot
    mov     r5, r1                @ source
    mov     r6, r2                @ length
    cmp     r4, #4
    bhs     sw_bad
    cmp     r6, #256
    bhi     sw_bad
    mov     r0, r4
    bl      save_ensure_slot
    cbnz    r0, sw_bad
    mov     r0, r4
    bl      save_lookup
    cbz     r0, sw_bad
    mov     r7, r0                @ slot cache pointer
    cbnz    r5, sw_have_src
    adds    r5, r7, #4            @ substitute cache ptr so NULL (e.g. len=0 clear) stays valid for PS_SET
sw_have_src:
    sub     sp, sp, #8
    movs    r0, #0
    str     r0, [sp]              @ flags
    mov     r3, r5                @ source for PS SET
    mov     r2, r6                @ length
    movw    r0, #:lower16:PS_UID_LOW
    movt    r0, #:upper16:PS_UID_LOW
    adds    r0, r0, r4
    adds    r0, r0, #1
    movw    r1, #:lower16:PS_UID_HIGH
    movt    r1, #:upper16:PS_UID_HIGH
    movw    r12, #0x15B8
    movt    r12, #0x0016
    orr     r12, r12, #1
    blx     r12                   @ PS_SET(uid_lo, uid_hi, len, src, flags)
    add     sp, sp, #8
    cbnz    r0, sw_bad
    str     r6, [r7]
    cbz     r6, sw_ok
    adds    r0, r7, #4
    mov     r1, r5
    mov     r2, r6
    bl      save_move
sw_ok:
    movs    r0, #0
    pop     {r3-r7, pc}
sw_bad:
    movs    r0, #0
    subs    r0, r0, #1
    pop     {r3-r7, pc}

api_save_read:
    push    {r4-r6, lr}
    mov     r4, r0                @ slot
    mov     r5, r1                @ destination
    mov     r6, r2                @ requested length
    cmp     r4, #4
    bhs     sr_bad
    mov     r0, r4
    bl      save_ensure_slot
    cbnz    r0, sr_bad
    mov     r0, r4
    bl      save_lookup
    cbz     r0, sr_bad
    ldr     r3, [r0]              @ stored length
    cmp     r3, #256
    bhi     sr_bad
    mov     r4, r3                @ return stored length
    cmp     r6, r3
    bls     sr_size_ok
    mov     r6, r3
sr_size_ok:
    cbz     r6, sr_done
    adds    r1, r0, #4
    mov     r0, r5
    mov     r2, r6
    bl      save_move
sr_done:
    mov     r0, r4
    pop     {r4-r6, pc}
sr_bad:
    movs    r0, #0
    subs    r0, r0, #1
    pop     {r4-r6, pc}

@ Remove all four save objects during uninstall.
save_ps_remove_all:
    push    {r3-r7, lr}
    get_resident_base r6, r5
    movw    r5, #:lower16:RT_SAVE_LOADED_OFF
    movt    r5, #:upper16:RT_SAVE_LOADED_OFF
    add     r7, r6, r5
    movs    r4, #0
spr_loop:
    movw    r0, #:lower16:PS_UID_LOW
    movt    r0, #:upper16:PS_UID_LOW
    adds    r0, r0, r4
    adds    r0, r0, #1
    movw    r1, #:lower16:PS_UID_HIGH
    movt    r1, #:upper16:PS_UID_HIGH
    movw    r12, #0x1564
    movt    r12, #0x0016
    orr     r12, r12, #1
    blx     r12                   @ PS_REMOVE(uid_lo, uid_hi)
    adds    r4, r4, #1
    cmp     r4, #4
    blo     spr_loop
    movs    r0, #0
    str     r0, [r7]
    pop     {r3-r7, pc}

@ memmove for nonempty spans.
save_move:
    mov     r3, r2
    cmp     r0, r1
    bls     sm_forward
    add     r0, r2
    add     r1, r2
sm_back:
    ldrb    r12, [r1, #-1]!
    strb    r12, [r0, #-1]!
    subs    r3, #1
    bne     sm_back
    bx      lr
sm_forward:
    ldrb    r12, [r1], #1
    strb    r12, [r0], #1
    subs    r3, #1
    bne     sm_forward
    bx      lr

