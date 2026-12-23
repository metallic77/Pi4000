/* one block at $F00000, the A500's cartridge ROM space: code, constants, (read-only) data, end marker */
SECTIONS
{
    . = 0xF00000;
    .text   : { *stubs.o(.text) *(.text*) }
    .rodata : { *(.rodata*) }
    .data   : { *(.data*) }
    .bss    : { *(.bss*) *(COMMON) }
    .endskip : { *(.endskip) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
