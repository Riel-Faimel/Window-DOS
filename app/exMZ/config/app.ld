OUTPUT_FORMAT(binary)
ENTRY(_start)

EXMZ_BASE = 0x400000;

SECTIONS {
    /* The header is read from the file only; it sits just below the image so
     * image_base can be page-aligned and equal to the image's link address. */
    . = EXMZ_BASE - 0x40;

    .exMZHead : {
        LONG(0x5A4D5845)                              /* "EXMZ" */
        LONG(0x40)                                    /* header_size */
        LONG(0x40 + (exmz_image_end - exmz_image_start))
        LONG(exmz_image_end - exmz_image_start)       /* image_size */
        LONG(exmz_memory_end - exmz_image_start)      /* memory_size */
        LONG(EXMZ_BASE)                               /* image_base */
        LONG(_start - EXMZ_BASE)                      /* entry RVA */
        LONG(0)                                       /* stack_size */
        LONG(0)                                       /* relocation_count */
        LONG(0)                                       /* relocation_table_offset */
        LONG(0)                                       /* flags */
        LONG(0)                                       /* checksum */
        LONG(0)                                       /* reserved[0] */
        LONG(0)                                       /* reserved[1] */
        LONG(0)                                       /* reserved[2] */
        LONG(0)                                       /* reserved[3] */
    }

    . = EXMZ_BASE;
    exmz_image_start = .;

    .text : SUBALIGN(1) {
        *(.text)
        *(.text.*)
        *(.rodata)
        *(.rodata.*)
        *(.data)
        *(.data.*)
    }

    .init_array : SUBALIGN(1) {
        __init_array_start = .;
        KEEP(*(.init_array))
        KEEP(*(.init_array.*))
        __init_array_end = .;
    }
    .fini_array : SUBALIGN(1) {
        __fini_array_start = .;
        KEEP(*(.fini_array))
        KEEP(*(.fini_array.*))
        __fini_array_end = .;
    }

    exmz_image_end = .;

    .bss : SUBALIGN(1) {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }

    exmz_memory_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.note)
        *(.note.*)
    }
}
