OUTPUT_FORMAT("elf64-x86-64")
ENTRY(_start)

SECTIONS
{
    . = 0x100000;

    .text ALIGN(0x10) :
    {
        *(.text*)
    }

    .rodata ALIGN(0x10) :
    {
        *(.rodata*)
    }

    .data ALIGN(0x10) :
    {
        *(.data*)
    }

    .bss ALIGN(0x10) :
    {
        *(COMMON)
        *(.bss*)
    }
}