/* The CE's font for characters 32 to 126: 8 rows of each, and their widths. */
    .section .rodata.__evo_font, "a"
    .global __evo_font
__evo_font:
    .incbin "font_ce.bin"

    .section .rodata.__evo_font_widths, "a"
    .global __evo_font_widths
__evo_font_widths:
    .incbin "font_ce_spacing.bin"

    .section .note.GNU-stack, ""
