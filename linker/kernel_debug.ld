OUTPUT_FORMAT("elf64-x86-64")
ENTRY(kernel_entry)

SECTIONS
{
    . = 0xFFFFFFFF80010000;

    .text ALIGN(0x10) :
    {
		*(.kernel_enter)
		*(.kernel)
        *(.text)
    }

	.rodata ALIGN(0x10) :
	{
		*(.rodata)
	}

	.data ALIGN(0x10) :
	{
		*(.data)
		*(.stack)
	}

	.bss ALIGN(0x10) :
	{
		__bss_start = .;
        *(.bss)
		*(.bss.*)
        *(COMMON)
		__bss_end = .;
	}
}


