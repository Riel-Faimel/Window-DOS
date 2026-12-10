[bits 32]

global r8169_irq_entry
extern r8169_irq_c

; RTL8102E 的中断入口。
; IDT 直接指向这里（中断门，IF 已由 CPU 清掉），所以：
;   1. 保存现场
;   2. 交给 C 侧 ack IntrStatus、更新 link 标志
;   3. 给 PIC 发 EOI（从片+主片都发；主片线多发一次无害）
;   4. 恢复现场返回
r8169_irq_entry:
    pusha
    call r8169_irq_c
    mov al, 0x20
    out 0xA0, al
    out 0x20, al
    popa
    iretd
