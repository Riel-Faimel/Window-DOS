#ifndef __include_interface_WMgr_hpp
#define __include_interface_WMgr_hpp

#include <global/type.hpp>
#include <interface/wm/syscall.hpp>
#include <interface/wm/wh.hpp>
#include <HL/container>
#include <String>

class WinHandle;

class WindowManager {
    friend class WinHandle;
    friend class ScreenManager;

    struct SyscallEntry {
        SyscallHandler *strategy;
        unsigned vector;
    };

    rtl::list<WinHandle *> handles;
    rtl::list<SyscallEntry> strategies;

    void *append(WinHandle *);
    void remove(void *);
    WinHandle *lookup(void *);
public:
    WindowManager();
    bool append(SyscallHandler *strategy, unsigned vector);
    SyscallHandler *strategy_for(unsigned vector);

    SDMHandle *sdm_open(String);
    CDMHandle *cdm_open(String);

    void close(SDMHandle *);
    void close(CDMHandle *);
    void close(WinHandle *);
};

extern WindowManager window_manager;

#endif
