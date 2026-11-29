[bits 32]

global _start
extern RuntimeMain
extern __CTOR_LIST__
extern __bss_start
extern __bss_end


section .start
_start:
    cli 
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x9FC00

    call RuntimeMain

    cli
.hang:
    hlt
    jmp .hang
