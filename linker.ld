ENTRY(_start)

SECTIONS
{
	/* H616 DRAM is mapped from 0x40000000; leave room for the boot header. */
    . = 0x40080000;

    .vectors : ALIGN(32)
    {
        KEEP(*(.vectors))
    }

    .text : ALIGN(4)
    {
        KEEP(*(.text.boot))
        *(.text*)
    }

    .rodata : ALIGN(4)
    {
        *(.rodata*)
    }

    .data : ALIGN(4)
    {
        *(.data*)
    }

    .bss (NOLOAD) : ALIGN(8)
    {
        __bss_start = .;

        *(.bss*)
        *(COMMON)

        __bss_end = .;
    }

    . = ALIGN(0x4000);

    .mmu_table (NOLOAD) :
    {
        __mmu_table_start = .;

        KEEP(*(.mmu_table))

        . = ALIGN(0x4000);

        __mmu_table_end = .;
    }

    . = ALIGN(8);

    __kernel_end = .;

    .heap (NOLOAD) : ALIGN(8)
    {
        __heap_start = .;
        . += 0x10000000;
        __heap_end = .;
    }

    . = ALIGN(16);

    /* one page each for FIQ IRQ abort undefined and SVC stacks */
    . += 0x5000;

    stack_top = .;
    __irq_stack_top = stack_top - 0x1000;
}
