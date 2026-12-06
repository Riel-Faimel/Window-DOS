#ifndef __kernel_arch_cpu_hpp
#define __kernel_arch_cpu_hpp

#include "arch.hpp"
#include <interface/exec/TCB.hpp>
#include <interface/mem/allocable.hpp>

namespace arch {
    
class CPU {
    CPUIndex cpuid{0};
    CPU *next_{nullptr};
    mem::ProtectMod mod = mem::ProtectMod::non_protect_non_map;
public:
    CPU();
    CPU(const CPU &) = delete;
    CPU &operator= (const CPU &) = delete;
    CPU *&next_node(){ return next_; }
    CPUIndex get_id(){ return cpuid; }
    mem::ProtectMod get_mod() const { return mod; }
    void set_mod(mem::ProtectMod mod_) { mod = mod_; }

    virtual CPUInfo get_info() = 0;

    // memory protect
    virtual void mem_protect() = 0;
    
    // scheduler control
    virtual void preempt() = 0;
    virtual void collabora() = 0;
    virtual void wake(TCB *tid) = 0;
    virtual void cut(TCB *tid, size_t num, void *argv) = 0;
    virtual void reg_int(TCB *tid, void *handler) = 0;
    virtual TCB *run(
        void (*)(size_t, void *), size_t, void *, mem::MemSpace, size_t time = 1, u8 ring = 3
    ) = 0;

    // interrupt regist
    enum class AccessControl : u8 {
        Public, Private, HardOnly
    };
    virtual bool regist_int_handler(
        void (*handler)(void), unsigned internum, AccessControl access
    ) = 0;
};

} // namespace arch 

#ifdef _x86
#include <arch/x86/x86.hpp>
#endif

#endif