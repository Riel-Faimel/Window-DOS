OUTPUT_FORMAT(binary)
ENTRY(_start)

SECTIONS {    
    . = 0x500;

    .exCOMHead : {
        LONG(0x4D4F4345)
        LONG(_start)
        LONG(code_fileoff)
        LONG(ADDR(.text))
        LONG(SIZEOF(.text) + SIZEOF(.init_array) + SIZEOF(.fini_array))
        LONG(0)              /* data_fileoff: no separate .data segment */
        LONG(0)              /* data_start   */
        LONG(0)              /* data_size    */
        LONG(SIZEOF(.bss))
        LONG(ADDR(.bss))
    }
    
    code_fileoff = . - 0x500;

    /*
     * Code, rodata and initialized data are one loaded blob.  A separate
     * .data section is avoided on purpose: SUBALIGN(1) keeps every input
     * byte-aligned, so the file layout is exactly VMA - 0x500 and the
     * loader cannot end up shifting the data relative to the symbols.
     */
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
    
    .bss : SUBALIGN(1) {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }

    . = 0x10000;
    
    /DISCARD/ : {
        *(.comment)
        *(.note)
        *(.note.*)
    }
}
