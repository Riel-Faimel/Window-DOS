#include <global/macro.hpp>
#include <interface/syscall/re.hpp>
#include <arch/cpu.hpp>
#include <stdio>
#include <multiCE/Multi-Channel_exec.hpp>
#include <mm/imm.hpp>
#include <WM/wm.hpp>
#include <SrvDevMgr/SDM.hpp>
#include <SrvDevMgr/DLS.hpp>

extern "C" [[noreturn]] void _Sexit();

struct renewDOSsyscall {
    static void handle(SyscallArgs &args);
    static void loop(size_t number, void *);
};
