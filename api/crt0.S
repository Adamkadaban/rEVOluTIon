/* Startup and exit for hosted-style Evo apps: `int main(void)`.
 *
 * Loader contract at _start:
 *   r0 = AppAPI *   r1 = image load base   r2 = heap low   r3 = heap high
 *   .bss is already zero and absolute words are already relocated.
 *
 * _start does not return through its own frame: exit() finishes in _Exit(),
 * which reloads the stack pointer saved here. A return from main() and an
 * exit() made deep in a call chain therefore leave by the same path.
 */
    .syntax unified
    .cpu    cortex-m33
    .thumb

/* Keep in step with struct evo_crt_state in libc/internal.h. */
    .equ    ST_SP,   16
    .equ    ST_ARGV, 20
    .equ    ST_SIZE, 24

    .section .text.entry, "ax", %progbits
    .global _start
    .type   _start, %function
    .thumb_func
_start:
    push.w  {r4-r11, lr}
    ldr     r4, =__evo_crt_state
    stm     r4, {r0-r3}             /* api, base, heap_low, heap_high */
    str.w   sp, [r4, #ST_SP]
    mov     r5, sp                  /* nine words were pushed: realign */
    bic     r5, r5, #7
    mov     sp, r5

    bl      __evo_run_init
    movs    r0, #0                  /* argc = 0 */
    add.w   r1, r4, #ST_ARGV        /* argv = { NULL } */
    bl      main
    bl      exit
    udf     #0                      /* exit() does not return */
    .pool
    .size   _start, . - _start

/* void _Exit(int status): skip handlers and return status to the loader. */
    .section .text._Exit, "ax", %progbits
    .global _Exit
    .type   _Exit, %function
    .thumb_func
_Exit:
    ldr     r1, =__evo_crt_state
    ldr.w   sp, [r1, #ST_SP]
    pop.w   {r4-r11, pc}
    .pool
    .size   _Exit, . - _Exit

    .section .bss.__evo_crt_state, "aw", %nobits
    .balign 4
    .global __evo_crt_state
    .type   __evo_crt_state, %object
__evo_crt_state:
    .space  ST_SIZE
    .size   __evo_crt_state, ST_SIZE

    .section .note.GNU-stack, "", %progbits

/* AAPCS helper used by 64-bit integer formatting: divide r1:r0 by r3:r2,
 * returning quotient in r1:r0 and remainder in r3:r2. Uses 32-bit ops only. */
    .section .text.__aeabi_uldivmod, "ax", %progbits
    .global __aeabi_uldivmod
    .type __aeabi_uldivmod, %function
    .thumb_func
__aeabi_uldivmod:
    push    {r4-r7, lr}
    movs    r4, #0
    movs    r5, #0
    movs    r6, #64
1:
    lsrs    r12, r1, #31
    lsrs    r7, r0, #31
    lsls    r0, r0, #1
    lsls    r1, r1, #1
    orrs    r1, r7
    lsrs    r7, r4, #31
    lsls    r4, r4, #1
    lsls    r5, r5, #1
    orrs    r5, r7
    orrs    r4, r12
    cmp     r5, r3
    bhi     2f
    blo     3f
    cmp     r4, r2
    blo     3f
2:
    subs    r4, r4, r2
    sbc     r5, r5, r3
    movs    r7, #1
    orrs    r0, r7
3:
    subs    r6, #1
    bne     1b
    mov     r2, r4
    mov     r3, r5
    pop     {r4-r7, pc}
    .size __aeabi_uldivmod, . - __aeabi_uldivmod
