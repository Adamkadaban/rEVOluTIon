@ Resident app loader: archive slots EVPA..EVPP and EV2I app images.
@ Each archive record is a class-0x11 object whose inner bytes are:
@   "EVAP" | version u32 | payload length u32 | catalog entry 72B | payload
@   version 1 payload: raw position-independent Thumb code, entry at offset 0
@   version 2 payload: one EV2I container (see SPEC.md), run by run_ev2i
@ Must start at DYNAMIC_OFF and end at or before 0x2240 (resolver.S).
@ Keep these in sync with runtime.S and evoker/tools/evopack.py.
.equ CATALOG_CAPACITY, 32
.equ DYN_SLOT_COUNT, 16
.equ APP_HEADER_SIZE, 0x54
.equ APP_CAT_OFF, 12
.equ DYNAMIC_OFF, 0x1E30

.equ APP_IMAGE_MAX, 0x10000             @ also the BSS offset within scratch
.equ APP_BSS_MAX, 0xF000
.equ APP_SCRATCH_SIZE, 0x1F000
.equ EV2I_HEADER_SIZE, 32
.equ EV2I_MAX_SIZE, 0x20020             @ + APP_HEADER_SIZE <= 0x20080 package limit

@ Fixed resident state (runtime.S). RT_APP_ACTIVE means the scratch is in use.
.equ RT_API_TABLE_OFF, 0xF00
.equ RT_SCRATCH_HANDLE_OFF, 0xF84
.equ RT_SCRATCH_PTR_OFF, 0xF88
.equ RT_DYN_COUNT_OFF, 0xFF0
.equ RT_DYN_ACTIVE_OFF, 0xFF4
.equ RT_APP_ACTIVE_OFF, 0xFF8

@ `start` is beyond ADR range here, so derive it from this block's offset.
    .macro resident_base rd, tmp
    adr.w   \rd, dynamic_base
    movw    \tmp, #DYNAMIC_OFF
    subs    \rd, \rd, \tmp
    .endm

dynamic_base:

dynamic_scan:
    push    {r3-r11, lr}
    resident_base r4, r0
    movw    r0, #HEADER_OFF
    adds    r5, r4, r0
    ldr     r6, [r5, #HDR_APP_COUNT]
    movw    r0, #CATALOG_OFF
    add     r10, r4, r0
    movs    r7, #0
dyn_scan_loop:
    cmp     r6, #CATALOG_CAPACITY
    bhs     dyn_scan_done
    mov     r0, r7
    bl      dyn_find
    cbz     r0, dyn_scan_next
    add     r1, r6, r6, lsl #3
    add     r2, r10, r1, lsl #3      @ catalog + index * 72
    mov     r8, r2
    adds    r0, r0, #APP_CAT_OFF
    movs    r3, #18
dyn_scan_copy:
    ldr     r1, [r0], #4
    str     r1, [r2], #4
    subs    r3, r3, #1
    bne     dyn_scan_copy
    strb    r7, [r8, #65]            @ catalog entry pad[0] = archive slot
    adds    r6, r6, #1
dyn_scan_next:
    adds    r7, r7, #1
    cmp     r7, #DYN_SLOT_COUNT
    blo     dyn_scan_loop
dyn_scan_done:
    ldr     r0, [r5, #HDR_APP_COUNT]
    subs    r1, r6, r0
    str.w   r1, [r4, #RT_DYN_COUNT_OFF]
    str.w   r6, [r4, #RT_API_TABLE_OFF + 48]   @ api_table app_count
    movs    r0, #0
    str.w   r0, [r4, #RT_APP_ACTIVE_OFF]       @ new session: drop stale state
    pop     {r3-r11, pc}

@ Find and bounds-check one archive package.
@ r0 = slot (0..15) -> r0 = package pointer or 0, r1 = version,
@ r2 = payload length. The package may be unaligned: word loads only.
dyn_find:
    push    {r3, lr}
    sub     sp, sp, #64
    add     r3, r0, #0xE800
    movw    r0, #0xE804
    movt    r0, #0xE815
    str     r0, [sp, #0]
    movw    r0, #0xE80F
    strh.w  r0, [sp, #4]
    strh.w  r3, [sp, #6]
    movs    r0, #0
    str     r0, [sp, #8]
    movs    r0, #0x11
    mov     r1, sp
    movs    r2, #8
    bl      fw_call_archive_lookup
    cbz     r0, dyn_find_done
    add     r1, sp, #16
    bl      fw_call_archive_desc
    ldr     r0, [sp, #16 + 0x24]     @ info+0x24 flash base, +0x1C inner offset
    cbz     r0, dyn_find_done
    ldr     r1, [sp, #16 + 0x1C]
    ldr     r3, [sp, #16 + 0x14]
    subs    r3, r3, r1
    bls     dyn_find_fail
    subs    r3, r3, #APP_HEADER_SIZE @ bytes available for the payload
    bls     dyn_find_fail
    add     r0, r0, r1
    ldr     r1, [r0, #0]
    movw    r2, #0x5645
    movt    r2, #0x5041              @ "EVAP"
    cmp     r1, r2
    bne     dyn_find_fail
    ldr     r1, [r0, #4]
    ldr     r2, [r0, #8]
    cbz     r2, dyn_find_fail
    cmp     r2, r3
    bhi     dyn_find_fail
    mov     r3, #APP_IMAGE_MAX
    cmp     r1, #1
    beq     dyn_find_size
    cmp     r1, #2
    bne     dyn_find_fail
    movw    r3, #:lower16:EV2I_MAX_SIZE
    movt    r3, #:upper16:EV2I_MAX_SIZE
dyn_find_size:
    cmp     r2, r3
    bls     dyn_find_done
dyn_find_fail:
    movs    r0, #0
dyn_find_done:
    add     sp, sp, #64
    pop     {r3, pc}

@ Load and run one archive app slot (r0 = 0..15). Returns app result.
dynamic_run_slot:
    push    {r3-r11, lr}
    resident_base r6, r1
    ldr.w   r1, [r6, #RT_DYN_ACTIVE_OFF]
    ldr.w   r2, [r6, #RT_APP_ACTIVE_OFF]
    orrs    r1, r1, r2               @ block nested dynamic launch
    bne     dyn_run_fail
    bl      dyn_find
    cbz     r0, dyn_run_fail
    movs    r3, #1
    adds    r0, r0, #APP_HEADER_SIZE
    cmp     r1, #1
    beq     dyn_run_raw
    str.w   r3, [r6, #RT_DYN_ACTIVE_OFF]
    mov     r1, r2
    bl      run_ev2i
    b       dyn_run_finish
dyn_run_raw:
    mov     r4, r0
    bl      app_scratch
    cbz     r0, dyn_run_fail
    str.w   r3, [r6, #RT_DYN_ACTIVE_OFF]
    str.w   r3, [r6, #RT_APP_ACTIVE_OFF]
    orr     r7, r0, #1
dyn_run_copy:
    ldrb    r1, [r4], #1
    strb    r1, [r0], #1
    subs    r2, r2, #1
    bne     dyn_run_copy
    dsb
    isb
    add     r0, r6, #RT_API_TABLE_OFF
    blx     r7
dyn_run_finish:
    resident_base r1, r2
    movs    r2, #0
    str.w   r2, [r1, #RT_DYN_ACTIVE_OFF]
    str.w   r2, [r1, #RT_APP_ACTIVE_OFF]
    pop     {r3-r11, pc}
dyn_run_fail:
    movs    r0, #0
    pop     {r3-r11, pc}

@ r6 = resident base -> r0 = scratch base, or 0 if none.
@ Uses the cached dynamic scratch allocation when present, otherwise falls
@ back to the in-resident trailing scratch layout if the header reserves it.
@ Preserves r1-r12; flags are unspecified on return.
app_scratch:
    movw    r0, #RT_SCRATCH_PTR_OFF
    ldr     r0, [r6, r0]
    cbz     r0, app_scratch_legacy
    bx      lr
app_scratch_legacy:
    movw    r0, #HEADER_OFF + HDR_TOTAL_SIZE
    ldr     r0, [r6, r0]
    cmp     r0, #APP_SCRATCH_SIZE
    bhs     app_scratch_inline
    push    {r1-r7, lr}
    sub     sp, sp, #4
    str     r12, [sp]
    movs    r0, #3
    movw    r1, #:lower16:APP_SCRATCH_SIZE
    movt    r1, #:upper16:APP_SCRATCH_SIZE
    bl      fw_call_alloc
    cbz     r0, app_scratch_alloc_fail
    mov     r4, r0
    bl      fw_call_resolve
    cbz     r0, app_scratch_alloc_fail
    str     r4, [r6, #RT_SCRATCH_HANDLE_OFF]
    str     r0, [r6, #RT_SCRATCH_PTR_OFF]
    ldr     r12, [sp]
    add     sp, sp, #4
    pop     {r1-r7, lr}
    bx      lr
app_scratch_alloc_fail:
    movs    r0, #0
    ldr     r12, [sp]
    add     sp, sp, #4
    pop     {r1-r7, lr}
    bx      lr
app_scratch_inline:
    subs    r0, r0, #APP_SCRATCH_SIZE
    ite     hi
    addhi   r0, r0, r6
    movls   r0, #0
    bx      lr

@ Validate, load and run an EV2I container.
@ r0 = container, r1 = bytes available -> r0 = app result, 0 on failure.
@ Nothing is written until the whole container has been validated.
@ Preserves r3-r11. The container may be unaligned: word loads only.
@   r4 container   r5 image size   r6 resident base   r7 entry offset
@   r8 bss size    r10 fixup count r11 scratch base   r12 fixup table
run_ev2i:
    push    {r3-r11, lr}
    mov     r4, r0
    resident_base r6, r0
    ldr.w   r0, [r6, #RT_APP_ACTIVE_OFF]
    cmp     r0, #0
    bne     ev2i_fail
    cmp     r1, #EV2I_HEADER_SIZE
    bls     ev2i_fail
    ldr     r0, [r4, #0]
    movw    r2, #0x5645
    movt    r2, #0x4932              @ "EV2I"
    cmp     r0, r2
    bne     ev2i_fail
    ldr     r0, [r4, #4]
    movs    r2, #2                   @ version 2, header_size 32
    movt    r2, #EV2I_HEADER_SIZE
    cmp     r0, r2
    bne     ev2i_fail
    ldr     r0, [r4, #0x1C]          @ flags
    cmp     r0, #0
    bne     ev2i_fail
    ldr     r5, [r4, #0x08]          @ image_size: 4..0x10000, word multiple
    subs    r0, r5, #1
    cmp     r0, #APP_IMAGE_MAX
    bhs     ev2i_fail
    lsls    r0, r5, #30
    bne     ev2i_fail
    ldr     r7, [r4, #0x0C]          @ entry_offset: even, inside image
    cmp     r7, r5
    bhs     ev2i_fail
    lsls    r0, r7, #31
    bne     ev2i_fail
    ldr.w   r8, [r4, #0x10]          @ bss_size: 0..0xF000, multiple of 8
    cmp     r8, #APP_BSS_MAX
    bhi     ev2i_fail
    tst     r8, #7
    bne     ev2i_fail
    ldr.w   r10, [r4, #0x14]         @ fixup_count: at most one per image word
    cmp     r10, r5, lsr #2
    bhi     ev2i_fail
    ldr     r0, [r4, #0x18]          @ fixup_offset: directly after the image
    add     r2, r5, #EV2I_HEADER_SIZE
    cmp     r0, r2
    bne     ev2i_fail
    add     r12, r4, r2
    add     r2, r2, r10, lsl #2      @ container length; cannot overflow
    cmp     r2, r1
    bhi     ev2i_fail
    bl      app_scratch
    cmp     r0, #0
    beq     ev2i_fail
    mov     r11, r0

    mov     r1, r12
    mov     r2, r10
    movs    r3, #0                   @ lowest acceptable next offset
    cbz     r2, ev2i_valid
ev2i_check:
    ldr     r0, [r1], #4
    cmp     r0, r3
    blo     ev2i_fail
    cmp     r0, r5
    bhs     ev2i_fail
    lsls    r3, r0, #30
    bne     ev2i_fail
    adds    r3, r0, #4
    subs    r2, r2, #1
    bne     ev2i_check
ev2i_valid:
    movs    r0, #1
    str.w   r0, [r6, #RT_APP_ACTIVE_OFF]

    add     r1, r4, #EV2I_HEADER_SIZE
    mov     r2, r11
ev2i_copy:
    ldr     r0, [r1], #4
    str     r0, [r2], #4
    cmp     r1, r12                  @ fixup table starts at image end
    bne     ev2i_copy

    add     r2, r11, #APP_IMAGE_MAX
    add     r3, r2, r8               @ bss end = heap low
    movs    r0, #0
ev2i_zero:
    cmp     r2, r3
    itt     ne
    strne   r0, [r2], #4
    bne     ev2i_zero

    mov     r2, r10
    cbz     r2, ev2i_start
ev2i_fixup:
    ldr     r0, [r12], #4
    ldr     r1, [r11, r0]
    add     r1, r1, r11
    str     r1, [r11, r0]
    subs    r2, r2, #1
    bne     ev2i_fixup
ev2i_start:
    dsb                              @ make the new code visible to fetch
    isb
    add     r0, r6, #RT_API_TABLE_OFF
    mov     r1, r11
    mov     r2, r3
    add     r3, r11, #APP_SCRATCH_SIZE
    add     r7, r7, r11
    orr     r7, r7, #1
    blx     r7
    resident_base r1, r2
    movs    r2, #0
    str.w   r2, [r1, #RT_APP_ACTIVE_OFF]
    pop     {r3-r11, pc}
ev2i_fail:
    movs    r0, #0
    pop     {r3-r11, pc}
dynamic_end:                         @ the following .org 0x2240 rejects overflow
