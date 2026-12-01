#include <arch/cpu.hpp>
#include <stdio>
#include <multiCE/Multi-Channel_exec.hpp>
#include <mm/imm.hpp>
#include <SrvDevMgr/SDM.hpp>

extern "C" [[noreturn]] void _Sexit();

struct renewDOSsyscall {
    static void handle(SyscallArgs &args);
};
