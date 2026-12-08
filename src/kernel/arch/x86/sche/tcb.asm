
struc TCB
    .vptr resd 1
    .next resd 1
    .prev resd 1
    .time_size resw 1
    .remain_size resw 1
    .int_handler resd 1
    .wait_handler resd 1
    .pcb resd 1
    .cut_tid resd 1
    .cut_num resd 1
    .cut_argv resd 1
endstruc

; X86TCB : TCB + X86Frame.
; Keep this layout in sync with x86_tcb.hpp / x86_frame.hpp.
struc X86TCB
    .base resb 40

    .context resb 0
    .xdi resd 1
    .xsi resd 1
    .xbp resd 1
    ._rxsp resd 1
    .xbx resd 1
    .xdx resd 1
    .xcx resd 1
    .xax resd 1
    .context_end resb 0

    .xip resd 1
    .xcs resd 1
    .xflag resd 1
    .xsp resd 1
    .xss resd 1
    .int_frame_end resb 0

    .xfs resd 1
    .xds resd 1
    .xes resd 1
    .xgs resd 1
    .cr3 resd 1
    .ldtr resd 1
endstruc

struc Frame
    .xax resd 1
    .xfs resd 1
    .ret_ resd 1
    .int_frame resb 0
    .xip resd 1
    .xcs resd 1
    .xflag resd 1
    .xsp resd 1
    .xss resd 1
endstruc
