ENTRY(reset)
SECTIONS {
  . = 0x10000000;
  .vectors : { KEEP(*(.vectors)) }
  .text : { *test_loader.o(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  .bss : { *(.bss*) *(COMMON) }
  . = 0x10200000;
  .resident : { *layout.o(.text) }
}
