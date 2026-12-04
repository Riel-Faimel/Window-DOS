#include "kernel.hpp"
#include <global/init.hpp>

#ifdef COMDebug
InitPriority(init_order::stream) ostream kout{&comout};
#else
InitPriority(init_order::stream) ostream kout{&vgatextout};
#endif

__attribute__((optimize("O0"), noreturn))
void LoaderMain(){
    TaskManager taskmgr;

    // init first CPU
    CurruentArchitecture cpu0{};
    cpu0.preempt();
    cpu0.mem_protect();
    asm volatile ("sti");

    //===INFO===
    kout << "==============\n"
         << "renew-DOS v0.2\n"
         << "==============\n"
         << "By Riel Faimel\n";

    // init work running on CPU0
    try {
        class Kernel {
        public:
            ClusterDeviceManager cdm{};
            StreamDeviceManager sdm{};
            PeripheralDeviceSpace pds{};
            KernelObjectManager kom{};
            KernelModule kernelmodule;
            SysVM svm;
        } renew_DOS;
        kout << "[BOOT] start INIT.COM\n";
        //asm volatile ("int $13");
        ASMLabelMark(LoaderMain_StartB_INIT_EXE)
        auto err = taskmgr.exec("B:\\INIT.COM", 0, nullptr);
        ASMLabelMark(INIT_Load_Done)
        switch (err) {
        case FexecExceptionCode::NoException: {
            thread::exit(); // init thread sleep
        } break;
        case FexecExceptionCode::OpenFileFailed: {
            kout << "[BOOT] <Exception> \"B:\\INIT.COM\" not found\n";
        } break;
        case FexecExceptionCode::DLSFault: {
            kout << "[BOOT] <Fault> File System Fault\n";
        } break;
        case FexecExceptionCode::NoExecutable: {
            kout << "[BOOT] <Fault> \"B:\\INIT.COM\" can execute\n";
        } break;
        default: {
            kout << "[BOOT] <Fault> Bad Fault\n";
        } break;
        }
        // Bad
        // I need Center Shell to keep user's control
        BasicShell bs;
        bs.main();
    } catch (...) {
        kout << "[BOOT] <exception>\n";
        thread::exit();
    }
}
