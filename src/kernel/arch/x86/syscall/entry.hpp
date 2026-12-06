#ifndef __kernel_arch_x86_syscall_entry_hpp
#define __kernel_arch_x86_syscall_entry_hpp

#include <interface/wm/syscall.hpp>
#include <interface/hardev/drvhead.hpp>
#include <interface/exec/TCB.hpp>
#include <arch/x86/sche/tcb.hpp>
#include "frame.hpp"

/** Compile-time syscall-number policies (no arch-specific trap numbers). */
struct NativeEax {
    static size_t number(size_t eax) { return eax; }
};
struct DosAh {
    static size_t number(size_t eax) { return (eax >> 8) & 0xFF; }
};

/**
 * One parameterized entry generator per syscall.
 *
 * Handler : struct with   static void handle(SyscallArgs &);
 * Vector  : the trap vector this syscall chooses (not known to the asm body)
 * name    : a unique C symbol for this entry
 * Mode    : NativeEax / DosAh, how to read the syscall number from eax
 *
 * The entry parses the frame it just built into SyscallArgs, calls the
 * module's handle, and then always transfers to the scheduler save path:
 * the caller parks here, the module's ring0 worker finishes the call and
 * wakes it with the result already in eax/CF.
 */
#define SYSCALL_ENTRY(Handler, Vector, name, Mode)                          \
    extern "C" void name();                                                 \
    struct name##_sh : SyscallHandler {                                     \
        void (*handler())() override { return &name; }                      \
        void handle(SyscallArgs &a) override { Handler::handle(a); }        \
    };                                                                      \
    name##_sh name##_instance;                                              \
    extern "C" void name##_enter(                                           \
        size_t *frame, size_t arg0, size_t arg1, size_t arg2, size_t arg3  \
    ) {                                                                     \
        SyscallArgs args{};                                                 \
        args.number = Mode::number(frame[0]);                               \
        args.arg0 = arg0;                                                   \
        args.arg1 = arg1;                                                   \
        args.arg2 = arg2;                                                   \
        args.arg3 = arg3;                                                   \
                                                                            \
        Handler::handle(args);                                              \
    }                                                                       \
    extern "C" __attribute__((naked)) void name() {                         \
        asm volatile (                                                      \
            "cli\n"                                                         \
            "cld\n"                                                         \
            "pushl $3\n"                                                    \
            "pushl %%eax\n"                                                 \
            "movl $0x30, %%eax\n"                                           \
            "movl %%eax, %%fs\n"                                            \
            "movl %%esp, %%eax\n"                                           \
            "pushl %%esi\n"                                                 \
            "pushl %%edx\n"                                                 \
            "pushl %%ecx\n"                                                 \
            "pushl %%ebx\n"                                                 \
            "pushl %%eax\n"                                                 \
            "call " #name "_enter\n"                                        \
            "movl 4(%%esp), %%ebx\n"                                        \
            "movl 8(%%esp), %%ecx\n"                                        \
            "movl 12(%%esp), %%edx\n"                                       \
            "movl 16(%%esp), %%esi\n"                                       \
            "addl $20, %%esp\n"                                             \
            "movl %%esp, %%eax\n"                                           \
            "jmp _Ssyscall_context\n"                                       \
            ::: "memory");                                                  \
    }                                                                       \
    InsideModuleRecord SyscallMod name##_mod {                              \
        Vector,                                                             \
        []() -> SyscallHandler * { return new name##_sh; }                  \
    };

#endif
