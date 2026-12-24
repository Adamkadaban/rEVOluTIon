@ Resident-shaped image around the real dynamic.S, with stubbed firmware calls.
    .syntax unified
    .thumb
    .text
    .equ HEADER_OFF, 0x2500
    .equ CATALOG_OFF, 0x2580
    .equ HDR_APP_COUNT, 8
    .equ HDR_TOTAL_SIZE, 40
    .global start, dynamic_scan, dynamic_run_slot, run_ev2i, guarded_call
    .type   dynamic_scan, %function
    .type   dynamic_run_slot, %function
    .type   run_ev2i, %function
    .p2align 3
start:
    .org 0x1E30
    .include "evoker/sdk/dynamic.S"
    .org 0x2240
fw_call_archive_lookup:
    ldr     r12, =stub_lookup
    bx      r12
fw_call_archive_desc:
    ldr     r12, =stub_desc
    bx      r12
fw_call_alloc:
    ldr     r12, =stub_alloc
    bx      r12
fw_call_resolve:
    ldr     r12, =stub_resolve
    bx      r12
    .ltorg
    .global stub_scratch, stub_alloc_count
    .thumb_func
stub_alloc:
    ldr     r1, =stub_alloc_count
    ldr     r2, [r1]
    adds    r2, #1
    str     r2, [r1]
    ldr     r0, =stub_scratch
    bx      lr
    .thumb_func
stub_resolve:
    bx      lr
    .ltorg

@ guarded_call(fn, a0, a1): seed r4-r11, call, return BADC0DE5 if any changed.
    .thumb_func
guarded_call:
    push    {r3-r11, lr}
    mov     r12, r0
    mov     r0, r1
    mov     r1, r2
    .irp    n,4,5,6,7,8,9,10,11
    mov     r\n, #(0x50 + \n)
    .endr
    blx     r12
    .irp    n,4,5,6,7,8,9,10,11
    cmp     r\n, #(0x50 + \n)
    bne     1f
    .endr
    pop     {r3-r11, pc}
1:  ldr     r0, =0xBADC0DE5
    pop     {r3-r11, pc}
    .ltorg
    .org 0x2F00

@ EV2I image linked at 0. api_table[0] points at the test's probe struct.
    .section .rodata
    .global app_image, app_image_end, app_fix_a, app_fix_b, app_fix_c, raw_app, raw_app_end
    .p2align 2
app_image:
    .word   0xDEADBEEF               @ entry is deliberately not at offset 0
    .thumb_func
app_entry:
    push    {r4-r11, lr}
    sub     sp, sp, #4
    ldr     r4, [r0]                 @ probe
    stmia   r4!, {r0-r3}
    mov     r5, sp
    str     r5, [r4], #4             @ probe.sp
    str     r9, [r4], #4             @ probe.r9
    ldr     r5, app_lit_data         @ relocated pointer to .data word
    ldr     r6, [r5]                 @ relocated pointer to itself-in-data
    str     r5, [r4], #4
    str     r6, [r4], #4
    ldr     r7, app_lit_bss          @ relocated .bss start
    str     r7, [r4], #4
    movs    r5, #0
1:  cmp     r7, r2                   @ OR together all bss up to heap low
    beq     2f
    ldr     r6, [r7], #4
    orrs    r5, r5, r6
    b       1b
2:  str     r5, [r4], #4
    ldr     r5, [r4]                 @ probe.callback
    cbz     r5, 3f
    blx     r5
3:  .irp    n,4,5,6,7,8,9,10,11      @ trash callee-saved, then restore
    mov     r\n, #-1
    .endr
    movw    r0, #0x1234
    add     sp, sp, #4
    pop     {r4-r11, pc}
    .p2align 2
app_lit_data: .word app_data - app_image
app_lit_bss:  .word 0x10000
app_data:     .word app_data - app_image
app_image_end:
    .equ    app_fix_a, app_lit_data - app_image
    .equ    app_fix_b, app_lit_bss - app_image
    .equ    app_fix_c, app_data - app_image
    .global app_entry_off
    .equ    app_entry_off, 4
raw_app:
    push    {r4, lr}
    ldr     r4, [r0]
    str     r0, [r4]
    adr     r1, raw_app
    str     r1, [r4, #4]
    ldr     r1, [r4, #40]
    cbz     r1, 1f
    blx     r1
1:  movw    r0, #0x4321
    pop     {r4, pc}
    .p2align 2
raw_app_end:
    .data
    .balign 4
    .global stub_alloc_count
stub_alloc_count:
    .word 0
    .bss
    .balign 8
    .global stub_scratch
stub_scratch:
    .space 0x1F000
