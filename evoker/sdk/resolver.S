@ Firmware-version binding table resolver and call trampolines.
@ Keep field order and offsets in sync with evoker/tools/profiles.py.
    .syntax unified
    .thumb

    .equ FW_SLOTS_OFF,          0x23F0
    .equ FW_SLOT_WORDS,         37
    .equ FW_PROFILES_OFF,       0x7020
    .equ FW_PROFILE_BYTES,      (37 * 4)

    .equ FW_OFF_OS_SIG0,        0
    .equ FW_OFF_OS_SIG1,        4
    .equ FW_OFF_OS_ID,          8
    .equ FW_OFF_ALLOC,          12
    .equ FW_OFF_RESOLVE,        16
    .equ FW_OFF_FREE,           20
    .equ FW_OFF_MODE_TRANSITION,24
    .equ FW_OFF_ARCHIVE_LOOKUP, 28
    .equ FW_OFF_ARCHIVE_DESC,   32
    .equ FW_OFF_ARCHIVE_RETIRE, 36
    .equ FW_OFF_ARCHIVE_CREATE, 40
    .equ FW_OFF_ARCHIVE_WRITE,  44
    .equ FW_OFF_VAR_LOOKUP,     48
    .equ FW_OFF_VAR_STATUS,     52
    .equ FW_OFF_VAR_VALUE,      56
    .equ FW_OFF_VAR_DELETE,     60
    .equ FW_OFF_PS_GET,         64
    .equ FW_OFF_PS_SET,         68
    .equ FW_OFF_PS_REMOVE,      72
    .equ FW_OFF_BOARD_CELL,     76
    .equ FW_OFF_LOCALE_PTR,     80
    .equ FW_OFF_LOCALE_SEL,     84
    .equ FW_OFF_LOCALE_EN,      88
    .equ FW_OFF_ROW_SOURCE,     92
    .equ FW_OFF_STOCK_ROWS,     96
    .equ FW_OFF_REBUILD_FLAG,   100
    .equ FW_OFF_APP_DIR,        104
    .equ FW_OFF_PY_META,        108
    .equ FW_OFF_STOCK_BOARD,    112
    .equ FW_OFF_SPINNER,        116
    .equ FW_OFF_SECOND_MOD,     120
    .equ FW_OFF_HOME_TITLE_ID,  124
    .equ FW_OFF_ROW_COUNT,      128
    .equ FW_OFF_MODE_QA_ID,     132
    .equ FW_OFF_MODULE_CLASS,   136
    .equ FW_OFF_DESCRIPTOR_ID,  140
    .equ FW_OFF_LOCALE_BYTES,   144

    .equ FW_IDX_BOARD_CELL,   19
    .equ FW_IDX_LOCALE_PTR,   20
    .equ FW_IDX_LOCALE_SEL,   21
    .equ FW_IDX_LOCALE_EN,    22
    .equ FW_IDX_ROW_SOURCE,   23
    .equ FW_IDX_STOCK_ROWS,   24
    .equ FW_IDX_REBUILD_FLAG, 25
    .equ FW_IDX_APP_DIR,      26
    .equ FW_IDX_PY_META,      27
    .equ FW_IDX_STOCK_BOARD,  28
    .equ FW_IDX_SPINNER,      29
    .equ FW_IDX_SECOND_MOD,   30
    .equ FW_IDX_HOME_TITLE_ID, 31
    .equ FW_IDX_ROW_COUNT,    32
    .equ FW_IDX_MODE_QA_ID,   33
    .equ FW_IDX_MODULE_CLASS, 34
    .equ FW_IDX_DESCRIPTOR_ID,35
    .equ FW_IDX_LOCALE_BYTES, 36

fw_resolve:
    push    {r4-r7, lr}
    movw    r0, #0x0000
    movt    r0, #0x0038
    ldr     r5, [r0]
    movw    r6, #0xB83D
    movt    r6, #0x96F3
    cmp     r5, r6
    bne     fw_resolve_fail
    ldr     r1, [r0, #0x14]       @ major/minor/revision word
    ldr     r2, [r0, #0x18]       @ build word
    movw    r4, #0x0000
    movt    r4, #0x0052
    ldr     r4, [r4]              @ readable OS signature word
    adr.w   r3, fw_slots
    movw    r6, #:lower16:FW_SLOTS_OFF
    movt    r6, #:upper16:FW_SLOTS_OFF
    subs    r3, r3, r6
    movw    r6, #:lower16:FW_PROFILES_OFF
    movt    r6, #:upper16:FW_PROFILES_OFF
    adds    r3, r3, r6
    ldr     r7, [r3], #4
    cbz     r7, fw_resolve_fail
fr_loop:
    ldr     r0, [r3, #FW_OFF_OS_SIG0]
    cmp     r0, r1
    bne     fr_next
    ldr     r0, [r3, #FW_OFF_OS_SIG1]
    cmp     r0, r2
    bne     fr_next
    ldr     r0, [r3, #FW_OFF_OS_ID]
    cmp     r0, r4
    bne     fr_next
    adr.w   r0, fw_slots
    movs    r1, #FW_SLOT_WORDS
fr_copy:
    ldr     r2, [r3], #4
    str     r2, [r0], #4
    subs    r1, r1, #1
    bne     fr_copy
    movs    r0, #1
    pop     {r4-r7, pc}
fr_next:
    add.w   r3, r3, #FW_PROFILE_BYTES
    subs    r7, r7, #1
    bne     fr_loop
fw_resolve_fail:
    movs    r0, #0
    pop     {r4-r7, pc}

@ r12 = slot word index -> r0 = value
fw_get_slot:
    adr.w   r0, fw_slots
    ldr.w   r0, [r0, r12, lsl #2]
    bx      lr

.macro FW_CALL name, field
\name:
    adr.w   r12, fw_slots
    ldr.w   r12, [r12, #\field]
    bx      r12
.endm

    FW_CALL fw_call_alloc,          FW_OFF_ALLOC
    FW_CALL fw_call_resolve,        FW_OFF_RESOLVE
    FW_CALL fw_call_free,           FW_OFF_FREE
    FW_CALL fw_call_mode_transition,FW_OFF_MODE_TRANSITION
    FW_CALL fw_call_archive_lookup, FW_OFF_ARCHIVE_LOOKUP
    FW_CALL fw_call_archive_desc,   FW_OFF_ARCHIVE_DESC
    FW_CALL fw_call_archive_retire, FW_OFF_ARCHIVE_RETIRE
    FW_CALL fw_call_archive_create, FW_OFF_ARCHIVE_CREATE
    FW_CALL fw_call_archive_write,  FW_OFF_ARCHIVE_WRITE
    FW_CALL fw_call_var_lookup,     FW_OFF_VAR_LOOKUP
    FW_CALL fw_call_var_status,     FW_OFF_VAR_STATUS
    FW_CALL fw_call_var_value,      FW_OFF_VAR_VALUE
    FW_CALL fw_call_var_delete,     FW_OFF_VAR_DELETE
    FW_CALL fw_call_ps_get,         FW_OFF_PS_GET
    FW_CALL fw_call_ps_set,         FW_OFF_PS_SET
    FW_CALL fw_call_ps_remove,      FW_OFF_PS_REMOVE

@ Board slots (unchanged across the 7.0/7.1 board ABI): getfb=22,
@ ticks=24, wait=23, rawkey=19, onlatch=15, onclear=16.
.macro FW_BOARD_CALL name, slotoffset
\name:
    adr.w   r12, fw_slots
    ldr.w   r12, [r12, #FW_OFF_BOARD_CELL]
    ldr.w   r12, [r12]
    ldr.w   r12, [r12, #\slotoffset]
    bx      r12
.endm

    FW_BOARD_CALL fw_board_getfb,   (22 * 4)
    FW_BOARD_CALL fw_board_ticks,   (24 * 4)
    FW_BOARD_CALL fw_board_wait,    (23 * 4)
    FW_BOARD_CALL fw_board_rawkey,  (19 * 4)
    FW_BOARD_CALL fw_board_onlatch, (15 * 4)
    FW_BOARD_CALL fw_board_onclear, (16 * 4)

    .org    0x23F0
fw_slots:
    .space  (FW_SLOT_WORDS * 4)
