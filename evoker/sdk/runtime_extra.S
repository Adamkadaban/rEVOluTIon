@ ---------------------------------------------------------------------------
@ AppAPI v2 helpers: back buffer, timing, richer drawing and save slots.
@ All helpers preserve callee-saved registers (r4-r11).
@ ---------------------------------------------------------------------------

backbuf_acquire:
    push    {r4, lr}
    movs    r0, #1
    movw    r1, #0x5800
    movt    r1, #0x0002          @ 153600 bytes = 320*240*2
    movw    r3, #0x62D1
    movt    r3, #0x0044
    blx     r3
    adr.w   r4, rt_bb_handle
    str     r0, [r4]
    movs    r1, #0
    str     r1, [r4, #4]          @ clear rt_bb_ptr even if allocation fails
    cbz     r0, bba_done
    movw    r3, #0x38E9
    movt    r3, #0x0044
    blx     r3
    str     r0, [r4, #4]
    cbnz    r0, bba_done
    bl      backbuf_release       @ free this launch's unresolved handle
bba_done:
    pop     {r4, pc}

backbuf_release:
    push    {r4, lr}
    adr.w   r4, rt_bb_handle
    ldr     r0, [r4]
    movs    r1, #0
    str     r1, [r4]
    str     r1, [r4, #4]          @ clear rt_bb_ptr
    adr.w   r4, rt_os_fb
    ldr     r1, [r4]
    adr.w   r4, api_table
    str     r1, [r4]              @ never leave api->fb pointing at freed storage
    cbz     r0, bbr_done
    movw    r3, #0x3BA5
    movt    r3, #0x0044
    blx     r3
bbr_done:
    pop     {r4, pc}

api_present:
    movs    r0, #0
    movs    r1, #240
api_present_rows:                 @ valid range [first, first+rows); else no-op
    cmp     r0, #240
    bhs     pr_done
    rsb     r2, r0, #240
    cmp     r1, r2
    bhi     pr_done
    cbz     r1, pr_done
    movw    r2, #640
    mul     r12, r0, r2           @ byte offset
    add     r2, r1, r1, lsl #2   @ five 128-byte chunks per row
    adr.w   r3, rt_os_fb
    ldr     r0, [r3, #4]          @ rt_bb_handle
    cbz     r0, pr_done
    ldr     r0, [r3, #8]          @ rt_bb_ptr
    cbz     r0, pr_done
    ldr     r1, [r3]
    cbz     r1, pr_done
    @ RGB565 requires halfword alignment; LDM/STM require word alignment.
    orr     r3, r0, r1
    tst     r3, #2
    bne     pr_halfwords
    push.w  {r4-r10, lr}
    add     r0, r0, r12
    add     r1, r1, r12
pr_loop:
    .rept   4
    ldmia.w r0!, {r3-r10}
    stmia.w r1!, {r3-r10}
    .endr
    subs    r2, r2, #1
    bne     pr_loop
    pop.w   {r4-r10, pc}
pr_halfwords:
    add     r0, r0, r12
    add     r1, r1, r12
    add     r12, r0, r2, lsl #7     @ rows*5*128 bytes
pr_half_loop:
    ldrh    r3, [r0], #2
    strh    r3, [r1], #2
    cmp     r0, r12
    bne     pr_half_loop
    bx      lr
pr_done:
    bx      lr

api_ticks:
    movw    r3, #0x3245           @ 0x443244 | 1
    movt    r3, #0x0044
    bx      r3

api_delay_ms:
    push    {r4-r6, lr}
    mov     r4, r0
    cbz     r4, dm_done
    bl      api_ticks
    mov     r5, r0
    movs    r6, #0
dm_loop:
    cbnz    r6, dm_elapsed       @ rejected wait: use the former tick poll
    cmp     r4, #10
    ite     hi
    movhi   r0, #10              @ bound requests as the stock utime path does
    movls   r0, r4
    movw    r3, #0xBADD          @ relative tick wait, board slot 23 via OS
    movt    r3, #0x0044
    blx     r3
    mov     r6, r0               @ zero on success
dm_elapsed:
    bl      api_ticks
    subs    r1, r0, r5          @ elapsed across wrap; tolerate early/late wake
    mov     r5, r0
    subs    r4, r4, r1
    bhi     dm_loop
dm_done:
    pop     {r4-r6, pc}

api_draw_pixel:
    cmp     r0, #320
    bhs     dp_done
    cmp     r1, #240
    bhs     dp_done
    adr.w   r12, api_table
    ldr     r12, [r12, #0]
    movw    r3, #320
    mul     r3, r1, r3
    add     r3, r3, r0
    lsls    r3, r3, #1
    add     r3, r3, r12
    strh    r2, [r3]
dp_done:
    bx      lr

isqrt32:
    movs    r1, #0
    movw    r2, #0
    movt    r2, #0x4000
sq_down:
    cmp     r2, r0
    bls     sq_loop
    lsrs    r2, r2, #2
    b       sq_down
sq_loop:
    cbz     r2, sq_done
    add     r3, r1, r2
    cmp     r0, r3
    blo     sq_else
    subs    r0, r0, r3
    lsrs    r1, r1, #1
    add     r1, r1, r2
    b       sq_next
sq_else:
    lsrs    r1, r1, #1
sq_next:
    lsrs    r2, r2, #2
    b       sq_loop
sq_done:
    mov     r0, r1
    bx      lr

api_fill_circle:
    push    {r3-r11, lr}
    mov     r10, r0
    mov     r11, r1
    mov     r9, r2
    mov     r4, r3
    adr.w   r12, api_table
    ldr     r8, [r12, #0]
    cmp     r9, #0
    ble     fc_done
    rsbs    r7, r9, #0           @ dy = -r
fc_loop:
    mov     r1, r9
    mul     r1, r1, r9
    mov     r0, r7
    mul     r0, r0, r7
    subs    r0, r1, r0
    bl      isqrt32
    mov     r6, r0               @ dx
    mov     r0, r10
    subs    r0, r0, r6
    add     r1, r11, r7
    lsls    r2, r6, #1
    adds    r2, r2, #1
    movs    r3, #1
    bl      fill_rect
    adds    r7, r7, #1
    cmp     r7, r9
    ble     fc_loop
fc_done:
    pop     {r3-r11, pc}

api_draw_line:
    push    {r3-r11, lr}
    sub     sp, sp, #24
    ldr     r4, [sp, #64]         @ color
    mov     r8, r0
    mov     r9, r1
    mov     r10, r2
    mov     r11, r3
    subs    r5, r10, r8           @ dx signed
    movs    r1, #1
    cmp     r5, #0
    bge     dl_dx_pos
    rsbs    r5, r5, #0
    rsbs    r1, r1, #0
dl_dx_pos:
    str     r1, [sp, #0]          @ sx
    subs    r6, r11, r9           @ y1-y0
    movs    r1, #1
    cmp     r6, #0
    bge     dl_dy_pos
    rsbs    r1, r1, #0
    b       dl_dy_done
dl_dy_pos:
    rsbs    r6, r6, #0
dl_dy_done:
    str     r1, [sp, #4]          @ sy
    add     r7, r5, r6            @ err = dx + dy
dslm_loop:
    mov     r0, r8
    mov     r1, r9
    mov     r2, r4
    bl      api_draw_pixel
    cmp     r8, r10
    bne     dl_step
    cmp     r9, r11
    beq     dslm_done
dl_step:
    lsls    r0, r7, #1            @ e2
    cmp     r0, r6
    blt     dl_no_x
    add     r7, r7, r6
    ldr     r1, [sp, #0]
    add     r8, r8, r1
dl_no_x:
    cmp     r0, r5
    bgt     dl_no_y
    add     r7, r7, r5
    ldr     r1, [sp, #4]
    add     r9, r9, r1
dl_no_y:
    b       dslm_loop
dslm_done:
    add     sp, sp, #24
    pop     {r3-r11, pc}

api_draw_rect:
    cmp     r2, #0
    ble     dr_empty
    cmp     r3, #0
    ble     dr_empty
    push    {r3-r11, lr}
    mov     r10, r0               @ x
    mov     r11, r1               @ y
    mov     r9, r2                @ w
    mov     r7, r3                @ h
    ldr     r4, [sp, #40]         @ color
    adr.w   r12, api_table
    ldr     r8, [r12, #0]
    mov     r0, r10
    mov     r1, r11
    mov     r2, r9
    movs    r3, #1
    bl      fill_rect
    mov     r0, r10
    add     r1, r11, r7
    subs    r1, r1, #1
    mov     r2, r9
    movs    r3, #1
    bl      fill_rect
    mov     r0, r10
    mov     r1, r11
    movs    r2, #1
    mov     r3, r7
    bl      fill_rect
    add     r0, r10, r9
    subs    r0, r0, #1
    mov     r1, r11
    movs    r2, #1
    mov     r3, r7
    bl      fill_rect
    pop     {r3-r11, pc}
dr_empty:
    bx      lr

api_draw_sprite:
    push    {r3-r11, lr}
    sub     sp, sp, #32
    ldr     r11, [sp, #76]        @ transparent
    str     r0, [sp, #8]          @ orig x
    str     r1, [sp, #12]         @ orig y
    mov     r5, r2                @ orig w
    str     r3, [sp, #24]         @ orig h
    cmp     r5, #0
    ble     ds_done
    cmp     r3, #0
    ble     ds_done
    mov     r6, r0
    cmp     r6, #0
    bge     ds_x0_ok
    movs    r6, #0
ds_x0_ok:
    add     r0, r0, r5
    cmp     r0, #320
    ble     ds_x1_ok
    movw    r0, #320
ds_x1_ok:
    str     r0, [sp, #0]
    subs    r8, r0, r6
    ble     ds_done
    ldr     r0, [sp, #12]
    mov     r7, r0
    cmp     r7, #0
    bge     ds_y0_ok
    movs    r7, #0
ds_y0_ok:
    ldr     r1, [sp, #24]
    add     r0, r0, r1
    cmp     r0, #240
    ble     ds_y1_ok
    movs    r0, #240
ds_y1_ok:
    str     r0, [sp, #4]
    subs    r9, r0, r7
    ble     ds_done
    ldr     r4, [sp, #72]         @ pixels
    ldr     r0, [sp, #12]         @ oy
    subs    r1, r7, r0
    mov     r2, r5
    mul     r1, r2, r1
    ldr     r3, [sp, #8]          @ ox
    subs    r0, r6, r3
    add     r1, r1, r0
    lsls    r1, r1, #1
    add     r10, r4, r1           @ src_row
    lsls    r0, r5, #1
    str     r0, [sp, #20]         @ src_stride
    adr.w   r0, api_table
    ldr     r4, [r0, #0]
    movw    r0, #320
    mul     r0, r7, r0
    add     r0, r0, r6
    lsls    r0, r0, #1
    add     r4, r4, r0            @ dst_row
    mov     r12, r9               @ rows left
ds_row:
    mov     r2, r4                @ dst
    mov     r1, r10               @ src
    mov     r0, r8                @ cols
ds_col:
    ldrh    r3, [r1], #2
    cmp     r3, r11
    beq     ds_skip
    strh    r3, [r2]
ds_skip:
    adds    r2, r2, #2
    subs    r0, r0, #1
    bne     ds_col
    ldr     r0, [sp, #20]
    add     r10, r10, r0
    add     r4, r4, #640
    subs    r12, r12, #1
    bne     ds_row
ds_done:
    add     sp, sp, #32
    pop     {r3-r11, pc}

api_draw_text_bg:
    push    {r3-r11, lr}
    mov     r6, r0                @ signed x cursor
    mov     r7, r1                @ y
    mov     r9, r2                @ string
    ldr     r10, [sp, #44]        @ scale (sixth argument)
    check_text_scale r10, dtb_done
    adr.w   r0, api_table
    ldr     r8, [r0, #0]          @ fb
dtb_loop:
    cmp     r6, #320
    bge     dtb_done              @ later cells cannot become visible
    ldrb    r1, [r9], #1
    cbz     r1, dtb_done
    cmp     r1, #0x20
    blt     dtb_q
    cmp     r1, #0x7F
    blt     dtb_ok
dtb_q:
    movs    r1, #0x3F
dtb_ok:
    subs    r2, r1, #0x20
    adr.w   r3, rt_font_spacing
    ldr     r3, [r3]
    ldrb    r5, [r3, r2]          @ advance in font columns
    adr.w   r0, font_ce
    add     r11, r0, r2, lsl #3   @ glyph
    mov     r0, r6
    mov     r1, r7
    mul     r2, r5, r10
    lsl     r3, r10, #3
    ldr     r4, [sp, #40]         @ bg
    bl      fill_rect
    mov     r0, r6
    mov     r1, r7
    mov     r2, r11
    ldr     r3, [sp]              @ saved fg
    mov     r4, r10
    bl      draw_char_ce
    mul     r0, r5, r10
    adds    r6, r6, r0
    bvs     dtb_done              @ passed INT_MAX, not a negative cursor
    b       dtb_loop
dtb_done:
    pop     {r3-r11, pc}

api_text_width:
    push    {r4, lr}
    bl      text_measure
    cmp     r1, #0
    it      ne
    movne   r0, #-1               @ saturate public u32 result
    pop     {r4, pc}

@ Exact scaled width in r1:r0. Even a 32-bit address space full of
@ eight-column characters at the maximum scale measures less than 2^63.
text_measure:
    push    {r4, r5}
    mov     r4, r1
    movs    r2, #0
    movs    r5, #0
    check_text_scale r4, tw_done
    adr.w   r12, rt_font_spacing
    ldr     r12, [r12]
    cbz     r0, tw_done
tw_loop:
    ldrb    r1, [r0], #1
    cbz     r1, tw_done
    cmp     r1, #0x20
    blt     tw_q
    cmp     r1, #0x7F
    blt     tw_ok
tw_q:
    movs    r1, #0x3F
tw_ok:
    subs    r1, r1, #0x20
    ldrb    r3, [r12, r1]
    umlal   r2, r5, r3, r4
    b       tw_loop
tw_done:
    mov     r0, r2
    mov     r1, r5
    pop     {r4, r5}
    bx      lr

@ save slots: 4 * (4-byte length + 256 data) at rt_save_area
@ Resolve slot to r0; retain arena base in r3 for buffer checks.
save_lookup:
    cmp     r0, #4
    bhs     ss_zero
    adr.w   r3, rt_save_area
    ldr     r3, [r3]
    cbz     r3, ss_zero
    movw    r12, #0x0104
    mla     r0, r0, r12, r3
    bx      lr
ss_zero:
    movs    r0, #0
    bx      lr

api_save_size:
    push    {r4, lr}
    bl      save_lookup
    cbz     r0, ss_ret
    ldr     r0, [r0]
    cmp     r0, #256
    bls     ss_ret
    movs    r0, #0
ss_ret:
    pop     {r4, pc}

api_save_write:
    push    {r4-r6, lr}
    cmp     r2, #256
    bhi     save_bad_buffer
    bl      save_lookup
    cbz     r0, save_bad_buffer
    mov     r4, r0
    cmp     r2, #0
    beq     sw_commit
    bl      save_check_buffer
    cbz     r0, save_bad_buffer
    movs    r0, #0
    str     r0, [r4]              @ mark empty while bytes are copied
    adds    r0, r4, #4
    bl      save_move
sw_commit:
    str     r2, [r4]              @ publish length only after data is complete
    movs    r0, #0
    pop     {r4-r6, pc}
save_bad_buffer:
    movs    r0, #0
    subs    r0, r0, #1
    pop     {r4-r6, pc}

api_save_read:
    push    {r4-r6, lr}
    bl      save_lookup
    cmp     r0, #0
    beq     save_bad_buffer
    adds    r5, r0, #4
    ldr     r0, [r0]
    cmp     r0, #256
    bhi     save_bad_buffer
    cmp     r2, r0
    bls     sr_use
    mov     r2, r0
sr_use:
    cbz     r2, sr_done
    mov     r4, r0                @ return stored length, not copied count
    bl      save_check_buffer
    cmp     r0, #0
    beq     save_bad_buffer
    mov     r0, r1
    mov     r1, r5
    bl      save_move
    mov     r0, r4
sr_done:
    pop     {r4-r6, pc}

@ memmove for nonempty spans; preserve r2 (write's pending length).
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

@ RTC wall-clock set (FTRTC011 write registers + COUNTER_LOAD).
api_set_time:
    push    {r4, r5, r6, lr}
    cmp     r0, #24
    bhs     ast_bad
    cmp     r1, #60
    bhs     ast_bad
    movw    r6, #0x2000
    movt    r6, #0x4010
    ldr     r4, [r6, #0x0c]
    movs    r5, #0
    str     r5, [r6, #0x24]
    str     r1, [r6, #0x28]
    str     r0, [r6, #0x2c]
    str     r4, [r6, #0x30]
    ldr     r2, [r6, #0x20]
    orr     r2, r2, #0x40
    str     r2, [r6, #0x20]
    movs    r0, #0
    pop     {r4, r5, r6, pc}
ast_bad:
    movs    r0, #0
    subs    r0, r0, #1
    pop     {r4, r5, r6, pc}

api_uninstall:
    push    {r4, lr}
    bl      persist_uninstall
    pop     {r4, pc}

api_ensure_persistent:
    @ A pending 2nd+ON unwind must not perform an extra save; the stock OS
    @ power path will handle checkpointing after we return to its pump.
    adr.w   r1, rt_power_request
    ldr     r0, [r1]
    cbnz    r0, aep_power
    push    {r4, lr}
    bl      persist_ensure_checkpoint
    pop     {r4, pc}
aep_power:
    movs    r0, #1
    bx      lr


@ ---------------------------------------------------------------------------
@ Post-install patch stage (executed from the copied resident itself).
@ Fixed offset 0xA20 so the Python loader can call base+0xA20|1.
@ ---------------------------------------------------------------------------
    .org 0xA20
post_install:
    push    {r3-r11, lr}
    adr.w   r6, start             @ resident payload base
    adr.w   r0, rt_install_handle
    ldr     r7, [r0]              @ allocation handle saved by loader
    @ copy stock rows (56 words) and append our 15th row
    movw    r0, #0x4B44
    movt    r0, #0x0053
    movw    r1, #:lower16:ROWS_OFF
    movt    r1, #:upper16:ROWS_OFF
    add     r2, r6, r1
    movs    r3, #56
pi_rows:
    ldr     r1, [r0], #4
    str     r1, [r2], #4
    subs    r3, r3, #1
    bne     pi_rows
    movw    r1, #:lower16:META_OFF
    movt    r1, #:upper16:META_OFF
    add     r0, r6, r1
    str     r0, [r2, #0]
    movw    r0, #0x055D
    strh    r0, [r2, #4]
    movw    r0, #0xE0D5
    strh    r0, [r2, #6]
    movs    r0, #1
    strb    r0, [r2, #8]
    movs    r0, #0
    strb    r0, [r2, #9]
    movw    r0, #1
    strh    r0, [r2, #10]
    movw    r1, #0xA0
    add     r0, r6, r1
    orr     r0, r0, #1
    str     r0, [r2, #12]
    movs    r1, #0
    str     r1, [r2, #16]
    str     r1, [r2, #20]
    str     r1, [r2, #24]
    str     r1, [r2, #28]
    @ copy stock Python metadata record (49 words)
    movw    r0, #0xC5FC
    movt    r0, #0x2009
    movw    r1, #:lower16:META_OFF
    movt    r1, #:upper16:META_OFF
    add     r2, r6, r1
    movs    r3, #49
pi_meta:
    ldr     r1, [r0], #4
    str     r1, [r2], #4
    subs    r3, r3, #1
    bne     pi_meta
    @ replace metadata short title with "Evo Tools"
    adr.w   r1, pi_name
    movw    r2, #:lower16:META_OFF
    movt    r2, #:upper16:META_OFF
    add     r2, r6, r2
    ldr     r0, [r1]
    str     r0, [r2]
    ldr     r0, [r1, #4]
    str     r0, [r2, #4]
    ldr     r0, [r1, #8]
    str     r0, [r2, #8]
    @ patch meta_getter literal
    movw    r2, #:lower16:META_OFF
    movt    r2, #:upper16:META_OFF
    add     r0, r6, r2
    str     r0, [r6, #0x94]
    @ app pointer table
    adr.w   r4, install_app_offsets
    movw    r2, #:lower16:APP_PTRS_OFF
    movt    r2, #:upper16:APP_PTRS_OFF
    add     r2, r6, r2
    movs    r3, #APP_COUNT
pi_apps:
    ldr     r0, [r4], #4
    add     r0, r0, r6
    orr     r0, r0, #1
    str     r0, [r2], #4
    subs    r3, r3, #1
    bne     pi_apps
    @ descriptor
    movw    r1, #:lower16:DESC_OFF
    movt    r1, #:upper16:DESC_OFF
    add     r2, r6, r1
    movs    r0, #0xB7
    str     r0, [r2, #0]
    movw    r1, #:lower16:META_OFF
    movt    r1, #:upper16:META_OFF
    add     r0, r6, r1
    str     r0, [r2, #4]
    add.w   r0, r6, #0x80
    orr     r0, r0, #1
    str     r0, [r2, #8]
    mov     r0, r6
    orr     r0, r0, #1
    str     r0, [r2, #12]
    add.w   r0, r6, #0x90
    orr     r0, r0, #1
    str     r0, [r2, #16]
    movw    r1, #0x4F43
    movt    r1, #0x4556
    str     r1, [r2, #20]
    str     r7, [r2, #24]
    @ home grid globals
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
    @ install persistence hooks / fake mode descriptor / table copy
    movw    r3, #:lower16:PERSIST_INSTALL_HOOKS_OFF
    movt    r3, #:upper16:PERSIST_INSTALL_HOOKS_OFF
    add     r3, r6, r3
    orr     r3, r3, #1
    blx     r3
    @ install title override
    bl      persist_install_title
    @ success marker
    movs    r0, #0x5A
    adr.w   r1, rt_install_mark
    str     r0, [r1]
    movs    r0, #1
    pop.w   {r3-r11, pc}

    .p2align 2
pi_name:
    .asciz  "Evoker"
    .p2align 2

@ r1 buffer, r2 nonzero copied count, r3 arena. Reject NULL, wrapped
@ ranges and spans touching any of the four private length words.
save_check_buffer:
    cbz     r1, sc_bad
    adds    r0, r1, r2
    bcs     sc_bad
    movs    r12, #4
sc_next:
    cmp     r0, r3
    bls     sc_ok
    adds    r3, #4
    cmp     r1, r3
    blo     sc_bad
    add     r3, #256
    subs    r12, #1
    bne     sc_next
sc_ok:
    movs    r0, #1
    bx      lr
sc_bad:
    movs    r0, #0
    bx      lr

api_poll_key:
    b       read_key

    .p2align 2
install_app_offsets:
@APP_TABLE_WORDS@
