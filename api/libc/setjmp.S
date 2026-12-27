/* jmp_buf holds r4-r11, sp and lr. */
    .syntax unified
    .cpu    cortex-m33
    .thumb

    .section .text.setjmp, "ax", %progbits
    .global setjmp
    .type   setjmp, %function
    .thumb_func
setjmp:
    mov     r12, sp
    stmia.w r0, {r4-r12, lr}
    movs    r0, #0
    bx      lr
    .size   setjmp, . - setjmp

    .section .text.longjmp, "ax", %progbits
    .global longjmp
    .type   longjmp, %function
    .thumb_func
longjmp:
    ldmia.w r0, {r4-r12, lr}
    mov     sp, r12
    movs    r0, r1
    it      eq
    moveq   r0, #1
    bx      lr
    .size   longjmp, . - longjmp

    .section .note.GNU-stack, "", %progbits
