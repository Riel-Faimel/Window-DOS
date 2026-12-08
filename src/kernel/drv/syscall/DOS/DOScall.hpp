#include <global/type.hpp>
#define ArchitectureDetail
#include <arch/cpu.hpp>
#include <interface/hardev/drvhead.hpp>
#include <thread>
#include <stdio>
#include <mdk/manager>

struct DOScall {
    static void handle(SyscallArgs &args);
    static bool submit(SyscallArgs &, TCB *, size_t *, size_t *) { return false; }
};
