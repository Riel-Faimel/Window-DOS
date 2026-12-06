#include "_multiCE.hpp"

extern "C" { multiCE Multi_Channel_executor; }

multiCE::multiCE() {}

void multiCE::cut(size_t, TCB *tid, size_t intnum, void *argv) {
    for (auto &cpu : cpu_list)
    if (true) { cpu.cut(tid, intnum, argv); return; }
}

void multiCE::reg_int(size_t, TCB *tid, void *handler) {
    for (auto &cpu : cpu_list)
    if (true) { cpu.reg_int(tid, handler); return; }
}

void multiCE::wake(size_t /*cpuid*/, TCB *tid) {
    for (auto &cpu : cpu_list)
    if (true) { cpu.wake(tid); return; }
}

TCB *multiCE::run(
    void (*func)(size_t, void *), size_t argc, 
    void *argv, mem::MemSpace ms, size_t time, u8 ring
) {
    for (auto &cpu : cpu_list)
    if (true) return cpu.run(func, argc, argv, ms, time, ring);
    return nullptr;
}