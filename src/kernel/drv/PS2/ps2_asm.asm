[bits 32]

global ps2_handler
extern ps2_handler_c
extern ps2_saved_eax
extern ps2_saved_eip
extern ps2_saved_cs
extern ps2_irq_source

ps2_handler:
    pusha
    mov [ps2_saved_eax], eax
    mov eax, [esp + 32]
    mov [ps2_saved_eip], eax
    mov eax, [esp + 36]
    mov [ps2_saved_cs], eax
    call ps2_handler_c
    mov al, 0x20
    cmp byte [ps2_irq_source], 0
    je .master_eoi
    out 0xA0, al
.master_eoi:
    out 0x20, al
    popa
    iretd
