@ Flash dumper payload for installer/dump_flash.py.
@ Copy `len` bytes from flash `start` to the framebuffer at destination
@ offset `shift` (no wrap), then write a 16-byte completion header at
@ framebuffer offset 0x257F0: u32 start, u32 len, u8 tag[8].
@ Params at payload+0x80: u32 start, u32 len, u32 shift, u8 tag[8].
@
@ Build: arm-linux-gnueabihf-gcc -mcpu=cortex-m33 -mthumb -c dump_payload.S
@        llvm-objcopy -O binary --only-section=.text dump_payload.o dump_payload.bin
.syntax unified
.thumb
.text
start:
    push    {r3-r11, lr}        @ 10 registers: keep SP 8-byte aligned for get_fb
    bl      get_fb
    mov     r8, r0
    adr     r9, start
    add.w   r4, r9, #0x80
    ldr     r5, [r4, #0]        @ flash start
    ldr     r6, [r4, #4]        @ length in bytes
    ldr     r10, [r4, #8]       @ framebuffer destination shift
    mrs     r11, primask
    cpsid   i                   @ prevent OS UI redraw during copy
    movs    r7, #0
1:  cmp     r7, r6
    bge     2f
    ldrh    r0, [r5, r7]
    add     r1, r7, r10
    strh    r0, [r8, r1]
    adds    r7, r7, #2
    b       1b
2:
    movw    r1, #0x57f0
    movt    r1, #0x0002         @ 0x257F0: completion header in framebuffer
    add     r3, r8, r1
    str     r5, [r3, #0]
    str     r6, [r3, #4]
    ldr     r2, [r4, #12]
    str     r2, [r3, #8]
    ldr     r2, [r4, #16]
    str     r2, [r3, #12]
    msr     primask, r11
    movs    r0, #1
    pop     {r3-r11, pc}

get_fb:
    @ Board slot 22: getfb. Stable across OS 7.0 and 7.1.
    movw    r3, #0xB100
    movt    r3, #0x2009
    ldr     r3, [r3]
    ldr     r3, [r3, #(22 * 4)]
    bx      r3

    .org    0x80
params:
    .space  0x20
