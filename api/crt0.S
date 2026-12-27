/* Startup and exit for apps with `int main(void)`.
 *
 * The loader (evoker/sdk/app_loader.c) calls the entry point with r0 = AppAPI *,
 * r1 = RAM base, r2 = heap low, r3 = heap high, r9 = GOT and sp = the app's own
 * stack. Addresses here must come from the GOT, never from literals.
 */
    .syntax unified
    .cpu    cortex-m33
    .thumb

/* Keep in step with struct evo_crt_state in libc/internal.h. */
    .equ    ST_SP,   16
    .equ    ST_ARGV, 20
    .equ    ST_SIZE, 24

    .macro  got_address reg, literal
    ldr     \reg, \literal
    ldr     \reg, [r9, \reg]
    .endm

    .section .text.entry, "ax", %progbits
    .global _start
    .type   _start, %function
    .thumb_func
_start:
    push.w  {r3-r11, lr}
    got_address r4, 1f
    stm     r4, {r0-r3}             /* api, base, heap_low, heap_high */
    str.w   sp, [r4, #ST_SP]
    bl      __evo_run_init
    movs    r0, #0                  /* argc = 0 */
    add.w   r1, r4, #ST_ARGV        /* argv = { NULL } */
    bl      main
    bl      exit
    udf     #0                      /* exit() does not return */
    .p2align 2
1:  .word   __evo_crt_state(GOT)
    .size   _start, . - _start

/* void _Exit(int status): skip handlers and return status to the loader. */
    .section .text._Exit, "ax", %progbits
    .global _Exit
    .type   _Exit, %function
    .thumb_func
_Exit:
    got_address r1, 1f
    ldr.w   sp, [r1, #ST_SP]
    pop.w   {r3-r11, pc}
    .p2align 2
1:  .word   __evo_crt_state(GOT)
    .size   _Exit, . - _Exit

/* Division by zero returns 0; libgcc's Linux version would call raise(). */
    .section .text.__aeabi_ldiv0, "ax", %progbits
    .global __aeabi_idiv0, __aeabi_ldiv0
    .type   __aeabi_idiv0, %function
    .type   __aeabi_ldiv0, %function
    .thumb_func
__aeabi_idiv0:
    .thumb_func
__aeabi_ldiv0:
    movs    r0, #0
    movs    r1, #0
    bx      lr
    .size   __aeabi_ldiv0, . - __aeabi_ldiv0

    .section .bss.__evo_crt_state, "aw", %nobits
    .balign 4
    .global __evo_crt_state
    .type   __evo_crt_state, %object
__evo_crt_state:
    .space  ST_SIZE
    .size   __evo_crt_state, ST_SIZE

    .section .note.GNU-stack, "", %progbits
