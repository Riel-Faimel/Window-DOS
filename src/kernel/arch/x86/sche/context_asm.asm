[bits 32]
global _Sint_sche, _Scall_yield, _Sint_yield, _Sring0_back, _Sring3_back, _Sexit
global _Srest, _Ssyscall_context, _Scut
global sche_entry
extern sche_c

%include ".\\src\\kernel\\arch\\x86\\sche\\tcb.asm"

; keep_context 的入口约定（低地址 -> 高地址）：
;   ret | eip | cs | eflag | esp | ss | ...
; 保存完上下文后 ret 到调用者指定的 ret 目标（通常是 _SscheN）。
; ring3 中断帧天然满足 eip|cs|eflag|esp|ss，只需在栈顶补一个 ret。
; ring0 中断帧只有 eip|cs|eflag，需要补 esp/ss。

sche_entry:
    mov ecx, [fs:4]
    push eax
    push ecx
    call sche_c
    ud2

; 调度继续点：keep_context 保存完上下文后 ret 到这里，
; eax 里放 handle_trap 的 code。
_Ssche0:
    mov eax, 0
    jmp sche_entry
_Ssche1:
    mov eax, 1
    jmp sche_entry
_Ssche3:
    mov eax, 3
    jmp sche_entry
_Ssche4:
    mov eax, 4
    jmp sche_entry
_Ssche5:
    mov eax, 5
    jmp sche_entry

_Sint_sche:
    cli
    pushad
    push fs
    mov eax, 0x30
    mov fs, eax
    mov eax, [fs:8]
    test eax, eax
    jz .noctx
    cmp word[eax + TCB.remain_size], 0
    jbe .docyte
    dec word[eax + TCB.remain_size]
.noctx:
    pop fs
    popad
    mov al, 0x20
    out 0x20, al
    iret

.docyte:
    pop fs
    mov al, 0x20
    out 0x20, al

    ; pushad 块在 esp；原始中断帧在 esp+32
    mov eax, [esp + 32]     ; eip
    mov ecx, [esp + 36]     ; cs
    mov edx, [esp + 40]     ; eflag
    test ecx, 3
    jz .ring0

    ; ring3：帧里已经有 esp/ss
    mov ebx, [esp + 44]     ; user esp
    mov esi, [esp + 48]     ; user ss
    push esi
    push ebx
    push edx
    push ecx
    push eax
    push dword _Ssche0
    jmp .go

.ring0:
    ; ring0：xsp 是 iret 之后的 esp = 原 eip 位置 + 12
    lea ebx, [esp + 44]
    push dword 0x10
    push ebx
    push edx
    push ecx
    push eax
    push dword _Ssche0

.go:
    ; 24 字节帧下面是 pushad 块，恢复原寄存器
    mov edi, [esp + 24]
    mov esi, [esp + 28]
    mov ebp, [esp + 32]
    mov ebx, [esp + 40]
    mov edx, [esp + 44]
    mov ecx, [esp + 48]
    mov eax, [esp + 52]
    jmp keep_context

_Sint_yield:
    ; 和时钟一样从硬件帧保存，但固定 code 1
    cli
    pushad
    push fs
    pop fs
    mov eax, [esp + 32]
    mov ecx, [esp + 36]
    mov edx, [esp + 40]
    test ecx, 3
    jz .ring0
    mov ebx, [esp + 44]
    mov esi, [esp + 48]
    push esi
    push ebx
    push edx
    push ecx
    push eax
    push dword _Ssche1
    jmp .go
.ring0:
    lea ebx, [esp + 44]
    push dword 0x10
    push ebx
    push edx
    push ecx
    push eax
    push dword _Ssche1
.go:
    mov edi, [esp + 24]
    mov esi, [esp + 28]
    mov ebp, [esp + 32]
    mov ebx, [esp + 40]
    mov edx, [esp + 44]
    mov ecx, [esp + 48]
    mov eax, [esp + 52]
    jmp keep_context

; call 版 yield：栈上是 ret，补一个 ring0 帧
_Scall_yield:
    pop edx
    pushfd
    pop eax
    cli
    mov ecx, esp
    push dword 0x10
    push ecx
    push eax
    push dword 0x08
    push edx
    push dword _Ssche1
    jmp keep_context

_Sring0_back:
    push dword[eax + X86TCB.xflag] ;eflag
    push dword[eax + X86TCB.xcs] ;cs
    push dword[eax + X86TCB.xip] ;eip
    mov esp, eax
    add esp, X86TCB.xds ;p t ds
    pop ds
    pop es
    pop gs
    pop edi
    mov cr3, edi
    lldt word[esp]
    sub esp, (X86TCB.ldtr - X86TCB.context) ;p t context
    mov al, 0x20
    out 0x20, al
    popa ;resume context
    mov esp, [esp - (X86TCB.context_end - X86TCB.xsp)] ;back
    sub esp, (Frame.xsp - Frame.xip) ;frame
    iret

_Sring3_back:
    pop fs
    pop ds
    pop es
    pop gs
    pop edi
    mov cr3, edi
    lldt word[esp] ;p t ldtr
    sub esp, (X86TCB.ldtr - X86TCB.context) ;p t context
    mov al, 0x20
    out 0x20, al
    popa
    iret

_Sexit:
    mov eax, 0x30
    mov fs, eax
    mov eax, 2
    jmp sche_entry

; rest(): 普通函数调用。栈上是 call 压的 ret；补成 ring0 帧。
_Srest:
    pop edx
    pushfd
    pop eax
    cli
    mov ecx, esp
    push dword 0x10
    push ecx
    push eax
    push dword 0x08
    push edx
    push dword _Ssche4
    jmp keep_context

; thread::cut：pending 已经挂在 TCB 上，保存后由 handle_trap(5) 处理。
_Scut:
    pop edx
    pushfd
    pop eax
    cli
    mov ecx, esp
    push dword 0x10
    push ecx
    push eax
    push dword 0x08
    push edx
    push dword _Ssche5
    jmp keep_context

; syscall entry: 调用者已构造 [xax][code=3][eip][cs][eflag][esp][ss]
; 这里把 xax 取出来、跳过 code，补 ret，变成 keep_context 的帧。
_Ssyscall_context:
    mov edx, [esp]
    add esp, 8
    push dword _Ssche3
    mov eax, edx
    jmp keep_context

keep_context:
    ; | ret | eip | cs | eflag | esp | ss | ...
    push fs
    push eax
    mov eax, 0x30
    mov fs, eax
    mov eax, esp
    mov esp, [fs:8]
    add esp, X86TCB.context_end
    ; | eax | fs | ret | eip | cs | eflag | ss | esp | oth...

.keep:
    pusha
    ; | context | eip | cs | ...

    add esp, (X86TCB.ldtr - X86TCB.context) ;p t ldtr
    sldt word[esp]
    mov edi, cr3
    push edi
    push gs
    push es
    push ds
    push dword[eax + Frame.xfs] ;fs
    push dword[eax + Frame.xss] ;ss
    push dword[eax + Frame.xsp] ;esp
    push dword[eax + Frame.xflag] ;eflag
    push dword[eax + Frame.xcs] ;cs
    push dword[eax + Frame.xip] ;eip
    push dword[eax + Frame.xax] ;eax

.done:
    add eax, Frame.ret_ ;p t ret
    mov esp, eax
    ret
