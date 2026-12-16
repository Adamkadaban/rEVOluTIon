SECTIONS {
  . = 0;
  .text : { *(.text.entry) *(.text*) *(.rodata*) *(.data*) *(.bss*) }
  /* Raw images have no GOT relocation pass or per-app r9 setup. */
  .got : { *(.got) *(.got.*) }
  ASSERT(SIZEOF(.got) == 0, "app requires a GOT; use file-local data")
  /DISCARD/ : { *(.ARM.exidx*) *(.comment*) *(.ARM.attributes*) *(.note*) }
}
