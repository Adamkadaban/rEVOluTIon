    .syntax unified
    .section .rodata.payload, "a", %progbits
    .balign 4
    .global image_start, image_end, fixup_start, fixup_end, app_entry, app_bss_size
image_start:  .incbin "app.image"
image_end:
    .balign 4
fixup_start:  .incbin "app.fixups"
fixup_end:
    .include "app.meta"
