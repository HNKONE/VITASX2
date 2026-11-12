/* SPDX-License-Identifier: GPL-3.0-or-later */
ENTRY(_start)
PHDRS { code PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); status PT_LOAD FLAGS(6); }
SECTIONS {
  . = 0x00100000;
  .text : { KEEP(*(.text.start)) *(.text*) } :code
  .rodata : { *(.rodata*) } :code
  . = ALIGN(4096);
  .data : { *(.data*) *(.sdata*) } :data
  .bss (NOLOAD) : { *(.bss*) *(.sbss*) *(COMMON) } :data
  .progress 0x00200000 (NOLOAD) : { KEEP(*(.progress)) } :status
  /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.note*) *(.eh_frame*) }
}
