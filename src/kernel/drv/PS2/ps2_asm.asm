[bits 32]

global ps2_handler
extern ps2_handler_c
extern ps2_saved_eax
extern ps2_saved_eip
extern ps2_saved_cs

ps2_handler:
    pusha
    mov [ps2_saved_eax], eax
    mov eax, [esp + 32]
    mov [ps2_saved_eip], eax
    mov eax, [esp + 36]
    mov [ps2_saved_cs], eax
    call ps2_handler_c
    mov al, 0x20
    out 0x20, al
    popa
    iretd
