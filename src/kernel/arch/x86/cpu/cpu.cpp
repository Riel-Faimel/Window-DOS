#pragma GCC optimize("Os")
#include "_cpu.hpp"
#include "../space.hpp"

namespace arch {

x86::x86(): CPU{}, idt{new descrptor::IDTEntry[256]}, 
gdt{new descrptor::GDTEntry[256]{}, 256, idt}, tss{gdt}, ldt{},
context{}, scheduler{context, context.create_thread(
    nullptr, 0, nullptr, mem::MemSpace{}, 0, 0, 0, 0, 0, 0
)}, info{ 
    .arch_type = CPUInfo::ArchType::x86,
    .cpu_nums = 1,
    .bit_num = 32,
    .Segmentation_support = 1,
    .paging_support = 1,
    .Segmentation_mode = 1,
    .paging_mode = 0,
    .FPU_suppport = 1,
}{
    auto per_cpu_seg = gdt.regist(new char[1024], 1024, descrptor::DType::Read_write, 0);
    asm volatile (
        "mov %0, %%eax\n"
        "mov %%eax, %%fs\n"
        "movl %1, %%fs:0\n"
        "movl %2, %%fs:4\n"
        "movl %3, %%fs:8\n"
        :
        : "r"(per_cpu_seg), "r"(this), "r"(&scheduler), "r"(scheduler.current())
        : "eax", "memory"
    );

    kout << "[CPU] id=";
    kout.hex((u16)get_id());
    kout << " up\n";
}

CPUInfo x86::get_info() { return info; }

void x86::mem_protect() {
    imagememorymanager.append_cpu(*this, mem::ProtectMod::higher);
}

void x86::preempt() { context.start_preemption(); }
void x86::collabora() { context.close_preemption(); }

void x86::wake(TCB *tid) { scheduler.wake(tid); }
void x86::cut(TCB *tid, size_t num, void *argv) { scheduler.cut(tid, num, argv); }
void x86::reg_int(TCB *tid, void *handler) { scheduler.reg_int(tid, handler); }

TCB *x86::run(void (*func)(size_t, void *), size_t argc, void *argv, mem::MemSpace space, size_t time, u8 ring) {
    auto *local = static_cast<arch::space *>(space.local());
    u32 cr3 = local ? local->cr3 : 0;
    u16 ldtr = local ? local->ldtr : 0;

    // raw/root 没有硬件状态，沿用当前内核页表。
    if (!cr3) asm volatile ("mov %%cr3, %0" : "=r"(cr3));

    TCB *tcb = context.create_thread(
        (void *)func, argc, argv, space, cr3, ldtr,
        ring == 0 ? 0x08 : 0x1B,
        ring == 0 ? 0x10 : 0x23,
        ring == 0 ? 0x10 : 0x23,
        ring == 0 ? 0x30 : 0x23
    );
    scheduler.enqueue(tcb, (u16)(time - 1));

    return tcb;
}

bool arch::x86::regist_int_handler(
    void (*handler)(), unsigned int internum, arch::CPU::AccessControl access
) {
    LocalDebugInfo(kout << "[CPU] +int handler:" << internum << '\n';)
    if (internum >= 256) return false;
    u8 dpl = (access == AccessControl::Public) ? 3 : 0;
    idt.regist(handler, internum, 0x08, dpl, true);
    return true;
}

} // namespace arch 