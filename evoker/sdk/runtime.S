    .syntax unified
    .thumb
    .text

.equ HEADER_OFF, 0x2500
.equ CATALOG_OFF, 0x2580
.equ PERSIST_OFF, 0x2E80
.equ PERSIST_API_CHECKPOINT_OFF, PERSIST_OFF + 0x560
.equ APP_PTRS_OFF, PERSIST_OFF + 0x3F00
.equ KEY_DOWN_OFF, PERSIST_OFF + 0x3F40
.equ SAVE_PS_OFF, PERSIST_OFF + 0x3F80
.equ SAVE_PS_WRITE_OFF, SAVE_PS_OFF + 0x08
.equ SAVE_PS_READ_OFF, SAVE_PS_OFF + 0x10

.equ HDR_MAGIC, 0
.equ HDR_VERSION, 4
.equ HDR_APP_COUNT, 8
.equ HDR_ICON_N_OFF, 12
.equ HDR_ICON_S_OFF, 16
.equ HDR_META_OFF, 20
.equ HDR_DESC_OFF, 24
.equ HDR_ROWS_OFF, 28
.equ HDR_SAVE_OFF, 32
.equ HDR_FONT_SPACING_OFF, 36
.equ HDR_TOTAL_SIZE, 40
.equ HDR_APPS_START, 44
.equ HDR_APP_OFFSETS, 0x40

    .org 0x0000
start:
event_entry:
    push    {r4, lr}              @ keep SP 8-byte aligned for firmware and C
    cbz     r0, ev_other
    ldrb    r3, [r0]
    cmp     r3, #2
    bne     ev_other
    ldrb    r3, [r0, #1]
    cmp     r3, #1
    bne     ev_other
    @ Clear per-session input/power state and save cache.
    adr.w   r4, rt_power_request
    movs    r0, #0
    str     r0, [r4]
    str     r0, [r4, #4]
    adr.w   r4, rt_save_loaded
    str     r0, [r4]
    adr.w   r4, rt_dyn_active
    str     r0, [r4]
    str     r0, [r4, #4]          @ rt_app_active
    bl      fw_resolve
    cbz     r0, ev_other
    @ Drop any cached buffer handle/pointer from a previous session.
    adr.w   r4, rt_bb_handle
    movs    r0, #0
    str     r0, [r4]
    str     r0, [r4, #4]
    bl      backbuf_acquire
    bl      resident_init
    adr.w   r4, rt_os_fb
    ldr     r0, [r4]
    cbz     r0, ev_no_display
    adr.w   r0, api_table
    bl      launcher_entry
    bl      backbuf_release
    @ If 2nd+ON was requested, leave App mode active and return to the OS
    @ pump so it processes the queued [5,0] event with the 2nd modifier set.
    adr.w   r4, rt_power_request
    ldr     r0, [r4]
    cbnz    r0, ev_finish
    movs     r12, #33              @ FW_IDX_MODE_QA_ID
    bl      fw_get_slot
    bl      fw_call_mode_transition
ev_finish:
    movs    r0, #0
    pop     {r4, pc}
ev_no_display:
    bl      backbuf_release
ev_other:
    movs    r0, #0
    pop     {r4, pc}

    .org 0x80
setup_entry:
    bx      lr

    .org 0x90
meta_getter:
    ldr     r0, [pc, #0]
    bx      lr
    .p2align 2
    .word   0

    .org 0xA0
icon_getter:
    adr.w   r2, start
    movw    r3, #:lower16:HEADER_OFF
    add     r3, r2, r3
    cmp     r0, #1
    ite     eq
    ldreq   r3, [r3, #HDR_ICON_S_OFF]
    ldrne   r3, [r3, #HDR_ICON_N_OFF]
    add     r0, r2, r3
    bx      lr

    .org 0xC0
    @ Compute the relocated Thumb address directly; do not trust cached RAM
    @ pointers across launches. Offsets below are byte offsets in AppAPI.
    .macro api_slot target, offset
    adr.w   r2, \target + 1
    str     r2, [r1, #\offset]
    .endm
resident_init:
    push    {r4-r6, lr}
    bl      fw_resolve
    cbnz    r0, ri_have_fw
    b.w     ri_done
ri_have_fw:
    bl      get_fb
    adr.w   r1, api_table
    adr.w   r3, rt_os_fb
    str     r0, [r3]
    ldr     r2, [r3, #8]          @ rt_bb_ptr relative to rt_os_fb
    cbnz    r2, ri_set_fb
    mov     r2, r0
ri_set_fb:
    str     r2, [r1, #0]          @ fb = back buffer (or OS fb fallback)
    @ The OS busy-indicator timer draws a spinner in the status area while a
    @ blocking event handler owns the UI thread. Stop it while our app runs.
    movs     r12, #29              @ FW_IDX_SPINNER
    bl      fw_get_slot
    movs    r2, #0
    strb    r2, [r0]
    @ Save area and font spacing come from the fixed layout header.
    adr     r4, start
    movw    r5, #:lower16:HEADER_OFF
    add     r5, r4, r5
    ldr     r6, [r5, #HDR_SAVE_OFF]
    add     r6, r6, r4
    str     r6, [r3, #12]         @ rt_save_area relative to rt_os_fb
    ldr     r6, [r5, #HDR_FONT_SPACING_OFF]
    add     r6, r6, r4
    str     r6, [r3, #16]         @ rt_font_spacing relative to rt_os_fb
    @ Core v1 table entries
    api_slot api_clear, 4
    api_slot api_fill_rect, 8
    api_slot api_draw_text, 12
    api_slot api_draw_text_center, 16
    api_slot api_draw_icon, 20
    api_slot api_wait_key, 24
    api_slot api_poll_key, 28
    api_slot api_delay, 32
    api_slot api_get_time, 36
    api_slot api_fill_round, 40
    api_slot api_run_app, 44
    ldr     r0, [r5, #HDR_APP_COUNT]
    str     r0, [r1, #48]
    @ v2 table entries
    api_slot api_present, 52
    api_slot api_ticks, 56
    api_slot api_delay_ms, 60
    api_slot api_fill_circle, 64
    api_slot api_draw_line, 68
    api_slot api_draw_rect, 72
    api_slot api_draw_pixel, 76
    api_slot api_draw_sprite, 80
    api_slot api_draw_text_bg, 84
    api_slot api_text_width, 88
    @ Save API trampolines (save_ps.S): 100=save_size, 92=save_write, 96=save_read
    movw    r2, #:lower16:SAVE_PS_OFF
    movt    r2, #:upper16:SAVE_PS_OFF
    add     r2, r4, r2
    orr     r2, r2, #1
    str     r2, [r1, #100]        @ save_size
    movw    r2, #:lower16:SAVE_PS_WRITE_OFF
    movt    r2, #:upper16:SAVE_PS_WRITE_OFF
    add     r2, r4, r2
    orr     r2, r2, #1
    str     r2, [r1, #92]         @ save_write
    movw    r2, #:lower16:SAVE_PS_READ_OFF
    movt    r2, #:upper16:SAVE_PS_READ_OFF
    add     r2, r4, r2
    orr     r2, r2, #1
    str     r2, [r1, #96]         @ save_read
    movs    r0, #5
    str     r0, [r1, #104]
    movw    r2, #:lower16:PERSIST_API_CHECKPOINT_OFF
    movt    r2, #:upper16:PERSIST_API_CHECKPOINT_OFF
    add     r2, r4, r2
    orr     r2, r2, #1
    str     r2, [r1, #108]
    api_slot api_set_time, 112
    api_slot api_uninstall, 116
    api_slot api_ensure_persistent, 120
    api_slot api_present_rows, 124
    movw    r2, #:lower16:KEY_DOWN_OFF
    movt    r2, #:upper16:KEY_DOWN_OFF
    add     r2, r4, r2
    orr     r2, r2, #1
    str     r2, [r1, #128]
    bl      dynamic_scan
ri_done:
    pop     {r4-r6, pc}

@ ---------------------------------------------------------------------------
@ API wrappers (AAPCS: args 0-3 in r0-r3, 5th arg at [sp] on entry)
@ ---------------------------------------------------------------------------
    .p2align 1
api_clear:
    push    {r3, r4, r8, lr}
    mov     r4, r0
    adr.w   r12, api_table
    ldr     r8, [r12, #0]
    movs    r0, #0
    movs    r1, #0
    movw    r2, #320
    movs    r3, #240
    bl      fill_rect
    pop.w   {r3, r4, r8, pc}

api_fill_rect:
    push    {r3, r4, r8, lr}
    ldr     r4, [sp, #16]
    adr.w   r12, api_table
    ldr     r8, [r12, #0]
    bl      fill_rect
    pop.w   {r3, r4, r8, pc}

api_draw_text:
    push    {r4, lr}
    ldr     r4, [sp, #8]
    bl      draw_text5
    pop     {r4, pc}

@ Largest scale with a positive signed 8*scale (glyph height / icon width).
    .macro check_text_scale reg, done
    cmp     \reg, #1
    blt     \done
    cmp     \reg, #(1 << 28)
    bhs     \done
    .endm

draw_text_center:
    push    {r3-r7, lr}
    mov     r5, r0                @ cx
    mov     r6, r1                @ y
    mov     r7, r2                @ str
    mov     r0, r2
    mov     r1, r4
    bl      text_measure          @ exact unsigned width in r1:r0
    lsrs    r1, r1, #1
    rrx     r0, r0
    asr     r12, r5, #31
    subs    r0, r5, r0
    sbc     r12, r12, r1          @ signed 64-bit cx - floor(width/2)
    mov     r1, r6
    mov     r2, r7
    ldr     r3, [sp]
    bl      draw_text_wide
    pop     {r3-r7, pc}

api_draw_text_center:
    push    {r4, lr}
    ldr     r4, [sp, #8]
    bl      draw_text_center
    pop     {r4, pc}

api_draw_icon:
    push    {r4-r6, lr}
    ldr     r4, [sp, #16]
    movs    r5, #8                @ same MSB-first 8-row layout as CE glyphs
    bl      draw_char_ce
    pop     {r4-r6, pc}

api_fill_round:
    push    {r3, r4, r8, lr}
    ldr     r4, [sp, #16]
    adr.w   r12, api_table
    ldr     r8, [r12, #0]
    bl      fill_round
    pop.w   {r3, r4, r8, pc}

api_wait_key:
    b.w     wait_key_ext

api_delay:
    cbz     r0, dl_done
dl_loop:
    subs    r0, r0, #1
    bne     dl_loop
dl_done:
    bx      lr

api_get_time:
    push    {r4, r5, r6, lr}
    mov     r4, r0
    mov     r5, r1
    movw    r6, #0x2000
    movt    r6, #0x4010
    ldr     r2, [r6, #8]
    ldr     r3, [r6, #4]
    cmp     r2, #23
    bls     gt_h_ok
    movs    r2, #0
gt_h_ok:
    cmp     r3, #59
    bls     gt_m_ok
    movs    r3, #0
gt_m_ok:
    cbz     r4, gt_no_h
    str     r2, [r4]
gt_no_h:
    cbz     r5, gt_no_m
    str     r3, [r5]
gt_no_m:
    pop     {r4, r5, r6, pc}

api_run_app:
    push    {r3-r7, lr}
    mov     r4, r0                 @ requested app index
    adr.w   r12, start
    movw    r3, #:lower16:HEADER_OFF
    movt    r3, #:upper16:HEADER_OFF
    add     r6, r12, r3            @ resident header
    ldr     r5, [r6, #HDR_APP_COUNT] @ built-in count
    cmp     r4, r5
    bhs     ra_dynamic
    adds    r3, r6, #HDR_APP_OFFSETS
    ldr     r2, [r3, r4, lsl #2]   @ image start offset
    cbz     r2, ra_fail
    add     r7, r4, #1
    cmp     r7, r5
    bhs     ra_last_builtin
    ldr     r1, [r3, r7, lsl #2]   @ next built-in image offset
    b       ra_bounded
ra_last_builtin:
    ldr     r1, [r6, #HDR_ICON_N_OFF] @ first asset after built-ins
ra_bounded:
    subs    r1, r1, r2             @ bytes available to this image
    blo     ra_fail
    cmp     r1, #4
    blo     ra_fail
    add     r0, r12, r2
    ldr     r2, [r0]
    ldr     r3, =0x49325645        @ EV2I
    cmp     r2, r3
    bne     ra_legacy
    cmp     r1, #32
    blo     ra_fail
    ldr     r2, [r0, #4]
    ldr     r3, =0x00200002        @ header size 32, version 2
    cmp     r2, r3
    bne     ra_fail
    bl      run_ev2i
    b       ra_done
ra_legacy:
    orr     r1, r0, #1
    adr.w   r0, api_table
    blx     r1
    b       ra_done
ra_dynamic:
    subs    r4, r4, r5             @ dynamic index
    adr.w   r2, rt_dyn_count
    ldr     r2, [r2]
    cmp     r4, r2
    bhs     ra_fail
    adr.w   r12, start
    movw    r3, #:lower16:CATALOG_OFF
    movt    r3, #:upper16:CATALOG_OFF
    add     r12, r12, r3
    adds    r0, r4, r5             @ catalog index
    add     r0, r0, r0, lsl #3    @ *9
    lsls    r0, r0, #3            @ *72
    add     r12, r12, r0
    ldrb    r0, [r12, #65]         @ archive slot stored in catalog pad
    bl      dynamic_run_slot
    b       ra_done
ra_fail:
    movs    r0, #0
ra_done:
    pop     {r3-r7, pc}
    .ltorg

    .p2align 1
fill_round:
    push    {r3-r11, lr}
    mov     r5, r0
    mov     r6, r1
    mov     r7, r2
    mov     r9, r3
    mov     r10, r4
    add     r0, r5, #4
    mov     r1, r6
    sub     r2, r7, #8
    mov     r3, r9
    mov     r4, r10
    bl      fill_rect
    add     r0, r5, #2
    add     r1, r6, #2
    sub     r2, r7, #4
    sub     r3, r9, #4
    mov     r4, r10
    bl      fill_rect
    mov     r0, r5
    add     r1, r6, #4
    mov     r2, r7
    sub     r3, r9, #8
    mov     r4, r10
    bl      fill_rect
    pop.w   {r3-r11, pc}

fill_rect:
    push    {r3-r7, lr}
    cmp     r2, #0
    ble     fr_done
    cmp     r3, #0
    ble     fr_done
    cmp     r0, #0
    bge     fr_xok
    add     r2, r2, r0
    movs    r0, #0
fr_xok:
    cmp     r1, #0
    bge     fr_yok
    add     r3, r3, r1
    movs    r1, #0
fr_yok:
    cmp     r2, #0
    ble     fr_done
    cmp     r3, #0
    ble     fr_done
    cmp     r0, #320
    bge     fr_done
    cmp     r1, #240
    bge     fr_done
    movw    r5, #320
    subs    r5, r5, r0
    cmp     r2, r5
    it      gt
    movgt   r2, r5
    movs    r5, #240
    subs    r5, r5, r1
    cmp     r3, r5
    it      gt
    movgt   r3, r5
    movw    r5, #0x0280
    mul     r5, r1, r5
    add     r5, r5, r8
    lsls    r7, r0, #1
    add     r5, r5, r7
    mov     r6, r3
    mov     r7, r2
    cmp     r7, #320
    beq.w   fr_full_width
fr_row:
    mov     r2, r5
    mov     r3, r7
fr_col:
    strh    r4, [r2], #2
    subs    r3, r3, #1
    bne     fr_col
    add.w   r5, r5, #640
    subs    r6, r6, #1
    bne     fr_row
fr_done:
    pop     {r3-r7, pc}

draw_text5:
    asr     r12, r0, #31
draw_text_wide:
    push    {r3-r11, lr}
    check_text_scale r4, dt5_done
    mov     r11, r12              @ signed 64-bit cursor in r11:r7
    mov     r6, r2
    mov     r7, r0
    mov     r8, r1
    adr.w   r9, rt_font_spacing
    ldr     r9, [r9]
    adr.w   r10, font_ce
dt5_loop:
    cmp     r11, #0
    blt     dt5_read
    bgt     dt5_done
    cmp     r7, #320
    bhs     dt5_done              @ advances are nonnegative
dt5_read:
    ldrb    r1, [r6], #1
    cmp     r1, #0
    beq     dt5_done
    cmp     r1, #0x20
    blt     dt5_q
    cmp     r1, #0x7F
    blt     dt5_ok
dt5_q:
    movs    r1, #0x3F
dt5_ok:
    subs    r2, r1, #0x20
    ldrb    r5, [r9, r2]
    cmp     r11, r7, asr #31      @ below INT_MIN: no cell can reach x=0
    bne     dt5_advance
    add     r2, r10, r2, lsl #3
    mov     r0, r7
    mov     r1, r8
    bl      draw_char_ce
dt5_advance:
    mul     r0, r5, r4
    adds    r7, r7, r0
    adc     r11, r11, #0
    b       dt5_loop
dt5_done:
    pop     {r3-r11, pc}

draw_char_ce:
    subs    r12, r5, #1
    cmp     r12, #7               @ one byte per row: only widths 1..8
    bls     dcr_start
    bx      lr
dcr_start:
    push.w  {r3-r11, lr}          @ 40 bytes: keep SP 8-aligned
    check_text_scale r4, dcc_return
    adr.w   r6, api_table
    ldr     r8, [r6]
    @ The CE font has at most eight columns. For the common 1x/2x sizes
    @ validate the whole cell once, then use halfword stores (also safe
    @ when drawing directly to the OS framebuffer).
    cmp     r4, #1
    beq     dcr_bounds
    cmp     r4, #2
    bne     dcr_clipped
dcr_bounds:
    mul     r6, r4, r5
    rsb     r6, r6, #320
    cmp     r0, r6
    bhi     dcr_clipped
    lsl     r6, r4, #3
    rsb     r6, r6, #240
    cmp     r1, r6
    bhi     dcr_clipped
    movw    r6, #320
    mla     r0, r1, r6, r0
    add     r0, r8, r0, lsl #1   @ row start
    movw    r6, #640
    mul     r9, r4, r6           @ row stride at this scale
    movs    r7, #8
    mov     r11, #0x80000000
    mov     r10, #-1
    rsb     r6, r5, #32
    lsl     r10, r10, r6          @ discard bits beyond proportional width
    cmp     r4, #1
    beq     dcr_single
dcr_row:
    ldrb    r6, [r2], #1
    ands    r6, r10, r6, lsl #24
    beq     dcr_next
dcr_col:
    clz     r1, r6
    lsr     r12, r11, r1
    eor     r6, r6, r12
    add     r1, r0, r1, lsl #2
    strh    r3, [r1]
    strh    r3, [r1, #2]
    strh    r3, [r1, #640]
    strh    r3, [r1, #642]
    cmp     r6, #0
    bne     dcr_col
dcr_next:
    add     r0, r0, r9
    subs    r7, r7, #1
    bne     dcr_row
    pop.w   {r3-r11, pc}

dcr_single:
    ldrb    r6, [r2], #1
    ands    r6, r10, r6, lsl #24
    beq     dcs_next
    mov     r1, r0
dcs_four:
    .irp    dx,0,2,4,6
    lsls    r6, r6, #1
    it      cs
    strhcs  r3, [r1, #\dx]
    .endr
    add     r1, r1, #8
    cmp     r6, #0
    bne     dcs_four
dcs_next:
    add     r0, r0, #640
    subs    r7, #1
    bne     dcr_single
    pop.w   {r3-r11, pc}

dcr_clipped:
    mov     r10, r1              @ current scanline y
    mov     r11, r4              @ scale
    mov     r4, r3               @ fill_rect color
    add     r3, r2, #8
    push    {r0-r3}              @ x origin, padding, next glyph row, end
dcc_row:
    ldr     r9, [sp]
    ldr     r2, [sp, #8]
    ldrb    r6, [r2], #1
    str     r2, [sp, #8]
    lsls    r6, r6, #24
    movs    r7, #0
dcc_col:
    lsls    r6, r6, #1
    bcc     dcc_skip
    mov     r0, r9
    mov     r1, r10
    mov     r2, r11
    mov     r3, r11
    bl      fill_rect
dcc_skip:
    adds    r9, r9, r11          @ positive scale: overflow is past the screen
    bvs     dcc_endrow
    adds    r7, r7, #1
    cmp     r7, r5
    blt     dcc_col
dcc_endrow:
    adds    r10, r10, r11
    bvs     dcc_done
    ldrd    r2, r3, [sp, #8]
    cmp     r2, r3
    bne     dcc_row
dcc_done:
    add     sp, sp, #16
dcc_return:
    pop.w   {r3-r11, pc}

get_fb:
    b       fw_board_getfb


.include "sdk/runtime_extra.S"

@ ---------------------------------------------------------------------------
@ Fixed tables and font
@ ---------------------------------------------------------------------------
    .org 0xC00
font_ce:
    .incbin "sdk/font_ce.bin"

    .p2align 2
    .org 0xF00
api_table:
    .space  0x84                  @ AppAPI v5 (132 bytes; v5 adds key_down)
    .org    0xF84
rt_scratch_handle:
    .space  4
rt_scratch_ptr:
    .space  4

    .org 0xFC0
rt_os_fb:
    .space  4
rt_bb_handle:
    .space  4
rt_bb_ptr:
    .space  4
rt_save_area:                     @ 0xFCC (hardcoded as RT_SAVE_AREA_OFF in save_ps.S)
    .space  4
rt_font_spacing:
    .space  4
rt_install_handle:
    .space  4
rt_install_mark:
    .space  4
rt_power_request:
    .space  4
rt_2nd_sticky:
    .space  4
rt_hold_key:
    .space  4
rt_hold_at:
    .space  4
rt_save_loaded:                   @ 0xFEC (RT_SAVE_LOADED_OFF in save_ps.S): bits 0..3 = slot cached
    .space  4
rt_dyn_count:                     @ 0xFF0 (hardcoded in dynamic.S): archive apps found
    .space  4
rt_dyn_active:                    @ 0xFF4 (hardcoded in dynamic.S): dynamic app running
    .space  4
rt_app_active:                    @ 0xFF8: EV2I loader guard
    .space  4

@ ---------------------------------------------------------------------------
@ Key polling with 2nd+ON awareness. Kept after the fixed tables so the
@ main runtime fits below font_ce at 0xC00.
@ ---------------------------------------------------------------------------
    .org 0x1000
read_key:
    push    {r4, lr}
    adr.w   r4, rt_power_request
    ldr     r0, [r4]
    cbnz    r0, rk_power
    adr.w   r4, rt_2nd_sticky
    ldr     r0, [r4]
    cbz     r0, rk_read_raw
    @ 2nd is armed: observe the separate ON latch through the board table.
    bl      fw_board_onlatch
    cbz     r0, rk_read_raw
    @ Mirror the armed 2nd modifier into OS input state so the queued [5,0]
    @ ON event takes the stock shifted path after we unwind to the OS pump.
    movs     r12, #30              @ FW_IDX_SECOND_MOD
    bl      fw_get_slot
    ldrb    r2, [r0]
    orr     r2, r2, #1
    strb    r2, [r0]
    adr.w   r1, rt_power_request
    movs    r0, #1
    str     r0, [r1]
rk_power:
    movs    r0, #15              @ K_CLEAR: unwind apps/launcher to OS
    pop     {r4, pc}
rk_read_raw:
    bl      fw_board_rawkey
    cbz     r0, rk_done
    cmp     r0, #54
    beq     rk_toggle_2nd
    adr.w   r1, rt_2nd_sticky
    movs    r2, #0
    str     r2, [r1]
    b       rk_done
rk_toggle_2nd:
    adr.w   r1, rt_2nd_sticky
    ldr     r2, [r1]
    eor     r2, r2, #1
    str     r2, [r1]
rk_done:
    pop     {r4, pc}

@ A clipped full-width fill is one contiguous band. Use aligned stores
@ as in present_rows; keep scalar stores for halfword-only surfaces.
fr_full_width:
    tst     r5, #3
    bne.w   fr_row
    lsls    r4, r4, #16
    orr     r4, r4, r4, lsr #16
    mov     r2, r4
    mov     r3, r4
    mov     r7, r4
    add     r6, r6, r6, lsl #2
    lsls    r6, r6, #2            @ 20 * 32 bytes per row
fr_band:
    stmia   r5!, {r2-r4, r7}
    stmia   r5!, {r2-r4, r7}
    subs    r6, r6, #1
    bne     fr_band
    pop     {r3-r7, pc}

    .org    0x1090
@ wait_key with direct held-arrow auto-repeat for v5 hardware.
wait_key_ext:
    push    {r3-r7, lr}
    adr.w   r4, rt_hold_key
    ldr     r5, [r4]
    ldr     r6, [r4, #4]
wke_loop:
    bl      read_key
    cbz     r0, wke_poll
    movs    r1, #0
    str     r1, [r4]
    str     r1, [r4, #4]
    pop     {r3-r7, pc}
wke_poll:
    movw    r1, #0x301E
    movt    r1, #0x4010
    ldrh    r1, [r1]
    ands    r1, #0x0F
    clz     r2, r1
    movs    r3, #32
    subs    r2, r3, r2
    cbz     r2, wke_release
    cmp     r2, r5
    bne     wke_new
    mov     r7, r2
    bl      api_ticks
    subs    r3, r0, r6
    bmi     wke_wait
    adds    r0, #120
    mov     r6, r0
    str     r6, [r4, #4]
    mov     r0, r7
    pop     {r3-r7, pc}
wke_new:
    str     r2, [r4]
    mov     r5, r2
    bl      api_ticks
    adds    r0, #500
    mov     r6, r0
    str     r6, [r4, #4]
    b       wke_wait
wke_release:
    movs    r2, #0
    str     r2, [r4]
    str     r2, [r4, #4]
wke_wait:
    movs    r0, #5
    bl      api_delay_ms
    b       wke_loop


