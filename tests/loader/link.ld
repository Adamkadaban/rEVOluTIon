SECTIONS {
  .text 0x10000000 : { KEEP(*(.vectors)) *(.text* .rodata*) . = ALIGN(4); *(.data*) }
  .resident 0x10100000 : { KEEP(*(.resident)) }
  .bss 0x38000000 (NOLOAD) : { *(.bss* COMMON) }
  stack_top = 0x38200000;
}
