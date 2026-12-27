/* Apps: .text runs in place from the archive, everything else is RAM.
 * The link addresses only tell the two apart; see evoker/tools/evimg.py. */
MEMORY {
  text (rx) : ORIGIN = 0x08000000, LENGTH = 0x200000
  ram (rwx) : ORIGIN = 0x20000000, LENGTH = 0x180000
}
SECTIONS {
  .text : {
    KEEP(*(.text.entry))
    *(.text .text.* .rodata .rodata.*)
    . = ALIGN(8);
  } > text

  .got : { *(.got.plt) *(.got) . = ALIGN(8); } > ram

  /* Constants that hold addresses need relocation, so they live here too. */
  .data : {
    *(.data.rel.ro* .data.rel.local* .data.rel*)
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
    . = ALIGN(8);
  } > ram

  .bss (NOLOAD) : {
    __bss_start = .;
    *(.bss .bss.* COMMON)
    . = ALIGN(8);
    __bss_end = .;
  } > ram

  /DISCARD/ : { *(.ARM.exidx* .ARM.extab* .eh_frame* .comment .note* .ARM.attributes) }
}
