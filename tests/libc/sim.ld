MEMORY { ram (rwx) : ORIGIN = 0x10000000, LENGTH = 4M }
SECTIONS {
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.data*) } > ram
  .bss (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(8); . += 0x4000; stack_top = .; } > ram
  /DISCARD/ : { *(.ARM.exidx*) *(.comment*) *(.note*) }
}
