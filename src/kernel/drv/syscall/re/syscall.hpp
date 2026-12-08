#include <global/macro.hpp>
#include <interface/syscall/re.hpp>
#include <arch/cpu.hpp>
#include <stdio>
#include <mdk/manager>

extern "C" [[noreturn]] void _Sexit();

struct renewDOSsyscall {
    static void handle(SyscallArgs &args);
    static void loop(size_t number, void *);
};
