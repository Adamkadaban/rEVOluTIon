/* Test copy of the app link layout described in SPEC.md. The SDK's own
 * api/app.ld is maintained separately. */
MEMORY {
  image (rwx) : ORIGIN = 0x00000, LENGTH = 0x10000
  bss   (rw)  : ORIGIN = 0x10000, LENGTH = 0xF000
}
SECTIONS {
  .image : {
    KEEP(*(.text.entry))
    *(.text .text.*)
    *(.rodata .rodata.*)
    *(.data.rel.ro .data.rel.ro.*)
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    KEEP(*(.init_array))
    __init_array_end = .;
    __fini_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
    KEEP(*(.fini_array))
    __fini_array_end = .;
    *(.data .data.*)
    . = ALIGN(4);
    __image_end = .;
  } > image
  .bss 0x10000 (NOLOAD) : {
    __bss_start = .;
    *(.bss .bss.* COMMON)
    . = ALIGN(8);
    __bss_end = .;
  } > bss
  __image_size = __image_end;
  __bss_size = __bss_end - __bss_start;
  __heap_low = __bss_end;
  __heap_high = 0x1F000;
  .got : { *(.got .got.* .igot .igot.*) }
  ASSERT(SIZEOF(.got) == 0, "app requires a GOT")
  /DISCARD/ : { *(.ARM.exidx* .ARM.extab* .comment* .ARM.attributes* .note* .eh_frame*) }
}
