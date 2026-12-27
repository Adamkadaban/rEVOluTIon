    .syntax unified
    .section .rodata.payload, "a", %progbits
    .balign 4
    .global app_image
app_image:  .incbin "test.bin"
