/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The agent goes into the unused ends of QSSR's code and constants: core/qssr_library.h has the same
 * numbers. Nothing may need writable memory or relocation. */
qssr_base = 0;
qb_slot = 0xb7f00;
SECTIONS {
  .text 0x2d400 : { *(.text .text.*) }
  text_end = .;
  ASSERT(text_end <= 0x30000, "too much code")
  .rodata 0xb1c00 : { *(.rodata .rodata.*) }
  rodata_end = .;
  ASSERT(rodata_end <= 0xb4000, "too many constants")
  .bad : { *(.data .data.* .bss .bss.* COMMON .got .got.* .init_array*) }
  ASSERT(SIZEOF(.bad) == 0, "writable data or relocations")
  /DISCARD/ : { *(.eh_frame* .comment .note* .gnu* .dyn* .hash .interp) }
}
