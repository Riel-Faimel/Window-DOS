#ifndef __kernel_MCE_Multi_Channel_exec_hpp
#define __kernel_MCE_Multi_Channel_exec_hpp

/**
 * multiCE (multi-Channel execator) is a global thread execator
 * for sth. of a core-local scheduler
 */
#include <global/type.hpp>
#include <interface/exec/TCB.hpp>
#include <interface/mem/allocable.hpp>

class multiCE {
public:
    multiCE();

    TCB *run(
        void (*)(size_t, void *), size_t, void *, mem::MemSpace, size_t time = 1, u8 ring = 3
    );
    void cut(size_t cpuid, struct TCB *tid, size_t intnum, void *argv);
    void wake(size_t cpuid, struct TCB *tid);
    void reg_int(size_t cpuid, struct TCB *tid, void *handler);
};

extern "C" {
    extern multiCE Multi_Channel_executor;
}

#endif