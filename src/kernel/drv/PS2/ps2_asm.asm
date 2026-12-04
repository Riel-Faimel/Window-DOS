[bits 32]

global ps2_handler
extern ps2_handler_c
extern ps2_saved_eax
extern ps2_saved_eip
extern ps2_saved_cs

; Debug capture: after pusha the stack is
;   | edi esi ebp esp ebx edx ecx eax | eip cs eflags |
ps2_handler:
    pusha
    mov [ps2_saved_eax], eax
    mov eax, [esp + 32]         ; interrupted eip
    mov [ps2_saved_eip], eax
    mov eax, [esp + 36]         ; interrupted cs
    mov [ps2_saved_cs], eax
    call ps2_handler_c
    ; EOI before popa: writing al here would otherwise clobber the
    ; interrupted context's eax that popa is about to restore.
    mov al, 0x20
    out 0x20, al
    popa
    iretd
