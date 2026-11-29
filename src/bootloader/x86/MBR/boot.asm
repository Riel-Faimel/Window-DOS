[org 0x7C00]
[bits 16]
jmp boot
nop

boot:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    mov [INFO.boot_device], dl
    cli

    call LoadKernel

    ;VGA text mode
    mov ax, 0x0003
    int 0x10

    call GetMemoryStatus

    ;A20 address bus
    in al, 0x92
    or al, 2
    out 0x92, al

    lgdt [_GDT]

    ;protect mode
    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp 0x08:promode

LoadKernel:
    ;read kernel to 0x10000
.LBA_read_loop:
    mov si, dap
    mov ah, 0x42
    int 0x13
    jc .CHS_mode

    push edx
    mov edx, [total_sectors]
    sub edx, 32
    mov [total_sectors], edx
    cmp edx, 0
    jle .done
    mov dx, word [dap.segment]
    add dx, 0x400
    mov word [dap.segment], dx
    mov edx, dword [dap.lba_low]
    add edx, 32
    mov dword [dap.lba_low], edx
    pop edx

    jmp .LBA_read_loop

.CHS_mode:
    mov bx, 0x1000

    mov ah, 0x02
    mov al, 32
    mov ch, 0
    mov cl, 1
    mov dh, 0
    int 0x13

    mov bx, 0x1400

    mov ah, 0x02
    mov al, 31
    mov ch, 0
    mov cl, 33
    mov dh, 0
    int 0x13
    push edx
.done:
    pop edx
    ret

GetMemoryStatus:
;touch memory
    mov eax, 0xE820
    mov ecx, 20
    mov edx, 0x534D4150
    xor ebx, ebx
    mov di, 0x5000
    mov [di + 20], dword 1

.loop:
    mov eax, 0xE820
    mov ecx, 20
    mov edx, 0x534D4150
    int 0x15

    jc $
    cmp eax, 0x534D4150
    jne $

    add di, 20
    inc byte [INFO.mmap_size]

    test ebx, ebx
    jnz .loop
.done:
    ret


[bits 32]
promode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax

    ;jmp .hang
    jmp 0x10000

gdt:
    dq 0x0000000000000000
    dq 0x00cf9a000000ffff
    dq 0x00cf92000000ffff

_GDT:
    dw $ - gdt - 1
    dd gdt

num:
    db '0123456789ABCDEF'
dap:
    db 0x10
    db 0
    .count: dw 32
    .offset: dw 0
    .segment: dw 0x1000
    .lba_low: dd 1
    .lba_high: dd 0
total_sectors:
    dd 256+128

times 320-($-$$) db 0
INFO:
    .boot_device db 0
    .mmap_size db 0

times 512-48-($-$$) db 0
PART:

times 510-($-$$) db 0
dw 0xAA55