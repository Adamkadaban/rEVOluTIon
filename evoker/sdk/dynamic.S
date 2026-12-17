@ Dynamic apps stored in archive slots EVPA..EVPP.
@ Each record is a class-0x11 archive object whose inner bytes are:
@   "EVAP" | version u32 | code length u32 | catalog entry 72B | Thumb code
@ Keep these in sync with runtime.S and evoker/tools/evopack.py.
.equ CATALOG_CAPACITY, 32
.equ DYN_SLOT_COUNT, 16
.equ DYN_CODE_MAX, 0x4000
.equ APP_HEADER_SIZE, 0x54
.equ APP_CAT_OFF, 12
.equ DYNAMIC_OFF, 0x2000

dynamic_base:

dynamic_scan:
    push    {r3-r11, lr}
    sub     sp, sp, #64
    adr.w   r4, dynamic_base
    movw    r0, #DYNAMIC_OFF
    sub     r4, r4, r0
    movw    r0, #HEADER_OFF
    add     r5, r4, r0
    ldr     r6, [r5, #HDR_APP_COUNT]
    movw    r0, #CATALOG_OFF
    add     r10, r4, r0
    add     r8, sp, #16
    movw    r0, #0xE804
    strh    r0, [sp, #0]
    movw    r0, #0xE815
    strh    r0, [sp, #2]
    movw    r0, #0xE80F
    strh    r0, [sp, #4]
    movs    r0, #0
    strh    r0, [sp, #8]
    movs    r7, #0
dyn_scan_loop:
    cmp     r6, #CATALOG_CAPACITY
    bhs.w   dyn_scan_done
    movw    r0, #0xE800
    add     r0, r0, r7
    strh    r0, [sp, #6]
    movs    r0, #0x11
    mov     r1, sp
    movs    r2, #8
    movw    r12, #0xA184             @ 0x0015A184 archive lookup
    movt    r12, #0x0015
    orr     r12, r12, #1
    blx     r12
    cmp     r0, #0
    beq.w   dyn_scan_next
    mov     r1, r8
    movw    r12, #0x3D30             @ 0x00103D30 describe archive record
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12
    ldr     r0, [r8, #0x24]          @ info+0x24 flash base, +0x1C inner offset
    cmp     r0, #0
    beq.w   dyn_scan_next
    ldr     r1, [r8, #0x1C]
    add     r0, r0, r1
    ldr     r1, [r0, #0]
    movw    r2, #0x5645
    movt    r2, #0x5041             @ 0x50415645 = "EVAP"
    cmp     r1, r2
    bne.w   dyn_scan_next
    ldr     r1, [r0, #4]
    cmp     r1, #1
    bne.w   dyn_scan_next
    ldr     r2, [r0, #8]
    cmp     r2, #0
    beq.w   dyn_scan_next
    cmp     r2, #DYN_CODE_MAX
    bhi.w   dyn_scan_next
    ldr     r3, [r8, #0x14]
    ldr     r1, [r8, #0x1C]
    cmp     r3, r1
    bls.w   dyn_scan_next
    subs    r3, r3, r1
    add     r1, r2, #APP_HEADER_SIZE
    cmp     r1, r3
    bhi.w   dyn_scan_next
    add     r1, r6, r6, lsl #3
    lsls    r1, r1, #3
    add     r2, r10, r1
    add     r0, r0, #APP_CAT_OFF
    movs    r3, #18
dyn_scan_copy:
    ldr     r1, [r0], #4
    str     r1, [r2], #4
    subs    r3, r3, #1
    bne     dyn_scan_copy
    add     r1, r6, r6, lsl #3
    lsls    r1, r1, #3
    add     r1, r10, r1
    strb    r7, [r1, #65]            @ catalog entry pad[0] = archive slot
    adds    r6, r6, #1
dyn_scan_next:
    adds    r7, r7, #1
    cmp     r7, #DYN_SLOT_COUNT
    blo     dyn_scan_loop
dyn_scan_done:
    ldr     r0, [r5, #HDR_APP_COUNT]
    subs    r1, r6, r0
    movw    r2, #0xFF0               @ rt_dyn_count
    add     r2, r4, r2
    str     r1, [r2]
    movw    r2, #0xF00               @ api_table[48] = app_count
    add     r2, r4, r2
    str     r6, [r2, #48]
    add     sp, sp, #64
    pop     {r3-r11, pc}

@ Load and run one archive app slot (r0 = 0..15). Returns app result.
dynamic_run_slot:
    push    {r3-r7, lr}
    sub     sp, sp, #64
    mov     r4, r0
    adr.w   r6, dynamic_base
    movw    r0, #DYNAMIC_OFF
    sub     r6, r6, r0
    movw    r0, #0xFF4               @ rt_dyn_active: block nested dynamic launch
    add     r0, r6, r0
    ldr     r1, [r0]
    cmp     r1, #0
    bne.w   dyn_run_fail
    movw    r0, #0xE804
    strh    r0, [sp, #0]
    movw    r0, #0xE815
    strh    r0, [sp, #2]
    movw    r0, #0xE80F
    strh    r0, [sp, #4]
    movw    r0, #0xE800
    add     r0, r0, r4
    strh    r0, [sp, #6]
    movs    r0, #0
    strh    r0, [sp, #8]
    movs    r0, #0x11
    mov     r1, sp
    movs    r2, #8
    movw    r12, #0xA184             @ 0x0015A184 archive lookup
    movt    r12, #0x0015
    orr     r12, r12, #1
    blx     r12
    cmp     r0, #0
    beq.w   dyn_run_fail
    mov     r1, sp
    add     r1, r1, #16
    movw    r12, #0x3D30             @ 0x00103D30 describe archive record
    movt    r12, #0x0010
    orr     r12, r12, #1
    blx     r12
    ldr     r0, [sp, #16 + 0x24]     @ info+0x24 flash base, +0x1C inner offset
    cmp     r0, #0
    beq.w   dyn_run_fail
    ldr     r1, [sp, #16 + 0x1C]
    add     r4, r0, r1
    ldr     r1, [r4, #0]
    movw    r2, #0x5645
    movt    r2, #0x5041             @ 0x50415645 = "EVAP"
    cmp     r1, r2
    bne.w   dyn_run_fail
    ldr     r1, [r4, #4]
    cmp     r1, #1
    bne.w   dyn_run_fail
    ldr     r2, [r4, #8]
    cmp     r2, #DYN_CODE_MAX
    bhi.w   dyn_run_fail
    cmp     r2, #0
    beq.w   dyn_run_fail
    ldr     r3, [sp, #16 + 0x14]
    ldr     r1, [sp, #16 + 0x1C]
    cmp     r3, r1
    bls.w   dyn_run_fail
    subs    r3, r3, r1
    add     r1, r2, #APP_HEADER_SIZE
    cmp     r1, r3
    bhi.w   dyn_run_fail
    movw    r3, #HEADER_OFF
    add     r3, r6, r3
    ldr     r3, [r3, #HDR_TOTAL_SIZE]
    movw    r1, #DYN_CODE_MAX
    sub     r3, r3, r1
    cmp     r3, #0
    ble.w   dyn_run_fail
    add     r5, r6, r3
    add     r4, r4, #APP_HEADER_SIZE
    mov     r0, r5
    movs    r3, r2
dyn_run_copy:
    cbz     r3, dyn_run_copied
    ldrb    r1, [r4], #1
    strb    r1, [r0], #1
    subs    r3, r3, #1
    b       dyn_run_copy
dyn_run_copied:
    movw    r0, #0xFF4
    add     r0, r6, r0
    movs    r1, #1
    str     r1, [r0]
    movw    r0, #0xF00               @ api_table
    add     r0, r6, r0
    orr     r1, r5, #1
    blx     r1
    mov     r4, r0
    movw    r0, #0xFF4
    add     r0, r6, r0
    movs    r1, #0
    str     r1, [r0]
    mov     r0, r4
    b       dyn_run_done
dyn_run_fail:
    movs    r0, #0
dyn_run_done:
    add     sp, sp, #64
    pop     {r3-r7, pc}
