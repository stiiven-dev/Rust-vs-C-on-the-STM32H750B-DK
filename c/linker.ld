/* Linker script for the C benchmark.
 *
 * Same two regions as rust/memory.x:
 *   FLASH = internal flash (128 KB), RAM = DTCM (128 KB, fast, not cached).
 * A linker script tells the linker WHERE in memory each kind of data goes.
 */
ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 128K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
}

/* Initial stack pointer = top of RAM (the stack grows downwards). */
_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
  /* The vector table must sit at the very start of flash: the CPU reads the
     initial stack pointer and the reset-handler address from here. */
  .isr_vector : { KEEP(*(.isr_vector)) } > FLASH

  .text : {
    *(.text*)
    . = ALIGN(4);
  } > FLASH

  .rodata : {
    *(.rodata*)
    . = ALIGN(4);
  } > FLASH

  /* Initialised globals: stored in flash, copied to RAM by Reset_Handler. */
  _sidata = LOADADDR(.data);
  .data : {
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT > FLASH

  /* Zero-initialised globals: only occupy RAM, cleared by Reset_Handler. */
  .bss : {
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  /* Make the link fail if less than 8 KB is left for the stack. */
  ._stack_check : {
    . = ALIGN(8);
    . = . + 0x2000;
  } > RAM

  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) }
}
