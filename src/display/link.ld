/* STANDALONE (18 Dec): code + data in Yaesu's analog-meter needle frames 0x203F0F10-0x2041EF74 (181 x 280x80 sprites, read
   only by the meter sprite call 0x20134C30/0x20134C74, which lean_spr now always skips: our panel replaces the meter).
   .bss stays past the file end (0x2042C000; the start-up copy carries 0x340000 bytes, to 0x2043FFFF). */
ENTRY(spr2_hook)
MEMORY
{
  CODE (rwx) : ORIGIN = 0x203F1000, LENGTH = 0x2041EF74 - 0x203F1000
  RAM  (rw)  : ORIGIN = 0x2042C000, LENGTH = 0x20440000 - 0x2042C000
}
SECTIONS
{
  .text : { *(.text.start) *(.text*) *(.rodata*) } > CODE
  .data : { *(.data*) } > CODE
  __code_end = .;
  .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) __bss_end = .; } > RAM
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) }
}
