#ifndef __kernel_TM_TM_hpp
#define __kernel_TM_TM_hpp

/**
 * TaskManager is global task start entry
 * task include thread and sources list
 */

#include <interface/exe_resolv.hpp>
#include <interface/exec/PCB.hpp>
#include <interface/wm/wh.hpp>
#include <HL/container>
#include <string>
#include <multiCE/Multi-Channel_exec.hpp>

enum class FexecExceptionCode : u8 {
    // done
    NoException,

    // exception
    OpenFileFailed,
    NoExecutable,

    // fault
    DLSFault,

    NoMemory,
};

class TaskManager {
    class MainLoader {
        rtl::array<ExecLoader *> loader_l;
    public:
        enum class ExceptionCode {
            NoError,

            UnknowFormat,

            NoMemory,
        };
        MainLoader();
        rtl::pair<ExceptionCode, void *> load(CDMHandle *);
        void append(ExecLoader *);
    } mainloader;

    rtl::list<PCB> pcb_l;
public:
    TaskManager();

    FexecExceptionCode exec(String, size_t, void *, PCB *parent = nullptr);
    void exit(u32 id, u32 code);
};

extern TaskManager *taskmgr;

#endif