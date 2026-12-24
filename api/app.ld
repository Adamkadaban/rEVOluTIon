MEMORY {
  image (rwx) : ORIGIN = 0, LENGTH = 0x10000
  bss (rw) : ORIGIN = 0x10000, LENGTH = 0xF000
}
SECTIONS {
  .image 0 : {
    KEEP(*(.text.entry))
    *(.text* .rodata* .data.rel.ro*)
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    KEEP(*(.init_array))
    __init_array_end = .;
    __fini_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
    KEEP(*(.fini_array))
    __fini_array_end = .;
    . = ALIGN(8);
    *(.data*)
    . = ALIGN(8);
    __image_end = .;
  } > image
  __image_size = SIZEOF(.image);

  .bss 0x10000 (NOLOAD) : {
    __bss_start = .;
    *(.bss* COMMON)
    . = ALIGN(8);
    __bss_end = .;
  } > bss
  __heap_low = __bss_end;
  __heap_high = 0x1F000;
  __bss_size = SIZEOF(.bss);

  .got : { *(.got .got.*) }
  ASSERT(SIZEOF(.got) == 0, "app requires a GOT")

  /DISCARD/ : { *(.ARM.exidx* .ARM.extab* .eh_frame* .comment .note* .ARM.attributes) }
  ASSERT(__image_end <= LENGTH(image), "image overflow")
  ASSERT(__bss_end <= __heap_high, "BSS overflow")
}
