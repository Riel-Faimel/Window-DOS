#include "kernel.hpp"

__attribute__((optimize("O0"), noreturn))
void LoaderMain(){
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
        KernelModule kernelmodule;
        SysVM svm;
#ifdef PerfTest
        kout << "[BOOT] perf test mode\n";
        Multi_Channel_executor.run(perf_main, 0, nullptr, {}, 1, 0);
        thread::exit();
#else
        kout << "[BOOT] start INIT.COM\n";
        //asm volatile ("int $13");
        ASMLabelMark(LoaderMain_StartB_INIT_EXE)
        auto err = taskmgr.exec("B:\\System\\INIT.COM", 0, nullptr);
        ASMLabelMark(INIT_Load_Done)
        switch (err) {
        case FexecExceptionCode::NoException: {
            thread::exit(); // init thread sleep
        } break;
        case FexecExceptionCode::OpenFileFailed: {
            kout << "[BOOT] <Exception> \"B:\\System\\INIT.COM\" not found\n";
        } break;
        case FexecExceptionCode::DLSFault: {
            kout << "[BOOT] <Fault> File System Fault\n";
        } break;
        case FexecExceptionCode::NoExecutable: {
            kout << "[BOOT] <Fault> \"B:\\System\\INIT.COM\" can execute\n";
        } break;
        default: {
            kout << "[BOOT] <Fault> Bad Fault\n";
        } break;
        }
        // Bad
        // I need Center Shell to keep user's control
        BasicShell bs;
        bs.main();
#endif
    } catch (exception::KMod &modex) {
        using namespace exception;
        switch (modex.code) {
        case KMod::UnknownRecordType: {
            kout << "Bad Record\n";
        } break;
        default: {
            kout << "Unknow KMod Fault\n";
        } break;
        }
        thread::exit();
    } catch (...) {
        kout << "[BOOT] <exception>\n";
        thread::exit();
    }
}
