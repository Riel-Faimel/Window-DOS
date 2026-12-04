OUTPUT_FORMAT("binary")
ENTRY(_start)

SECTIONS {
    . = 0x10000;
    
    .start : {
        *(.start)
    }
    
    .text : {
        *(.text)
        *(.text.*)
        *(.text*)
    }

    /* Global constructors.  RuntimeMain walks this table forwards, so the
     * layout order is the run order.  Tiers live in <global/init.hpp>;
     * GCC encodes init_priority P as .ctors.(65535-P), hence REVERSE keeps
     * the small tier in front.  Unannotated ctors follow in link order. */
    .ctors : {
        __CTOR_LIST__ = .;
        LONG(-1)
        KEEP(*(REVERSE(SORT_BY_NAME(.ctors.*))))
        KEEP(*(.ctors))
        LONG(0)
        __CTOR_END__ = .;
    } 
    
    .rodata : {
        *(.rodata)
        *(.rodata.*)
        *(.rdata*)
    }
    
    .data : {
        *(.data)
        *(.data.*)
    }

    .insidemods : SUBALIGN(1) {
        __inside_mods_begin = .;
        *(.insidemods)
        *(.insidemods.*)
        __inside_mods_end = .;
    }

    .weak : {
        *(.weak)
    }

    .eh_frame : {
        __eh_frame_start = .;
        KEEP(*(.eh_frame))
        __eh_frame_end = .;
        __gcc_except_table_start = .;
        KEEP(*(.gcc_except_table))
        __gcc_except_table_end = .;
    }
    
    .bss : {
        __bss_start = .;
        *(COMMON)
        *(.bss)
        *(.bss.*)
        . = ALIGN(4096);
        __bss_end = .;
    }

    . = ALIGN(4);
    __kernel_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.note)
    }
}