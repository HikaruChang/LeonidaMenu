/* Everything in one segment; build.py gives START. */
PHDRS { module PT_LOAD FLAGS(7); }
SECTIONS {
  . = START;
  .text   : { *(.text.start) *(.text*) } :module
  .rodata : { *(.rodata*) } :module
  .data   : { *(.data*) *(.bss*) *(COMMON) } :module
  /DISCARD/ : { *(.comment) *(.eh_frame*) *(.note*) *(.llvm*) }
}
