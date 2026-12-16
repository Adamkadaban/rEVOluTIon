@ Return 1 while raw scancode r0 is held in the Evo key matrix.
api_key_down:
    subs    r0, r0, #1
    cmp     r0, #64
    bhs     kd_no
    lsrs    r1, r0, #3
    movw    r2, #0x301E
    movt    r2, #0x4010
    lsls    r1, r1, #1
    subs    r2, r2, r1
    ldrh    r2, [r2]
    movs    r1, #7
    ands    r0, r0, r1
    lsrs    r0, r2, r0
    ands    r0, r0, #1
    bx      lr
kd_no:
    movs    r0, #0
    bx      lr
