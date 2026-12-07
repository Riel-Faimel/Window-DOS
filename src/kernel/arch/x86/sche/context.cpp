#include "_context.hpp"

namespace arch {


X86Context::X86Context() {
    interrupt_distributor.reg_int(&_Sexit, 0x20);
    interrupt_distributor.reg_int(&_Srest, 0x33);
}

void X86TCB::tcb_push(TCBField field, size_t value) {
    frame.xsp -= 4;

    switch (field) {
    case TCBField::flags:
        *(size_t *)frame.xsp = frame.xflag;
        break;
    case TCBField::ip:
        *(size_t *)frame.xsp = frame.xip;
        break;
    case TCBField::word:
        *(size_t *)frame.xsp = value;
        break;
    }
}

void X86TCB::tcb_set_ip(size_t ip) {
    frame.xip = ip;
}

TCB *X86Context::create_thread(
    void *func, size_t argc, void *argv, mem::MemSpace space, size_t cr3, u16 ldtr,
    size_t code_seg, size_t data_seg, size_t gs, size_t fs
) {
    auto *tcb = new X86TCB{};

    X86Frame &frame = tcb->frame;

    frame.context.xdx = (size_t)argv;
    frame.context.xax = argc;
    frame.xip = (size_t)func;
    frame.xcs = code_seg & 0xFFFF;

    // x86 stacks grow down: xsp must start at the top of the allocation,
    // not at its base (the first push writes at xsp - 4).
    // 栈地址交给 mm：这里只声明目标空间是否分页、用户/可写。
    // space.local() 为空（root/{}）时即使 cr3 非 0 也不是分页空间，
    // 仍要保留 identity 映射（raw::map 只接受 image == preimage）。
    mem::MemAttr attrs{};
    attrs.ring = static_cast<u8>(code_seg & 3);
    attrs.write = 1;
    attrs.paged = (cr3 && space.local()) ? 1 : 0;

    auto *stack = memorymanager.alloc(space, thread_stack_size, attrs);
    frame.xsp = ((size_t)stack + thread_stack_size) & ~(size_t)3;

    frame.xss = data_seg & 0xFFFF;
    frame.xfs = fs & 0xFFFF;
    frame.xds = data_seg & 0xFFFF;
    frame.xes = data_seg & 0xFFFF;
    frame.xgs = gs & 0xFFFF;
    frame.cr3 = cr3;
    frame.ldtr = ldtr;

    return tcb;
}

void X86Context::destroy(TCB *tcb) {
    auto *x86tcb = static_cast<X86TCB *>(tcb);
    auto *frame = &x86tcb->frame;

    if (frame->xsp) {
        memorymanager.dlloc(
            {}, reinterpret_cast<void *>(frame->xsp - thread_stack_size), thread_stack_size
        );
    }
    operator delete (x86tcb);
}

HotFunc [[noreturn]] void X86Context::switch_to(TCB &next) {
    auto *x86tcb = static_cast<X86TCB *>(&next);
    X86Frame *frame = &x86tcb->frame;

    if ((frame->xcs & 3) == 0) {
        // ring0
        asm volatile (
            "movl %0, %%fs:8\n"
            "mov %1, %%esp\n"
            "mov %2, %%eax\n"
            "jmp _Sring0_back\n"
            :
            : "r"(&next), "r"(frame->xsp), "r"(&next)
            : "eax", "memory"
        );
    } else {
        // ring3
        asm volatile (
            "movl %0, %%fs:8\n"
            "mov %1, %%esp\n"
            "jmp _Sring3_back\n"
            :
            : "r"(&next), "r"(&frame->xfs)
            : "memory"
        );
    }

    __builtin_unreachable();
}

void X86Context::idle() {
    // There is no runnable task, so there is no current TCB: fs:8 may still
    // point at a destroyed one.  Clear it, acknowledge the interrupt that
    // brought us here, then halt with interrupts enabled; the next IRQ has
    // to be able to wake the scheduler loop again.
    asm volatile (
        "movl $0, %%fs:8\n"
        "movb $0x20, %%al\n"
        "outb %%al, $0xA0\n"
        "outb %%al, $0x20\n"
        "sti\n"
        "hlt\n"
        "cli\n"
        :
        :
        : "eax", "memory"
    );
}

void X86Context::start_preemption() {
    interrupt_distributor.reg_irq(&_Sint_sche, IRQ::time);
}

void X86Context::close_preemption() {
    interrupt_distributor.reg_irq(&basic_time_handler, IRQ::time);
}

} // namespace arch
