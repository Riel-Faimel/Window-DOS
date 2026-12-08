#ifndef __include_interface_wm_wh_hpp
#define __include_interface_wm_wh_hpp

#include <global/type.hpp>
#include <interface/exec/TCB.hpp>
#include <HL/queue>

class WinHandle {
    void *id_ = nullptr;
protected:
    friend class WindowManager;
    WinHandle();
    virtual ~WinHandle();

public:
    void *id() const noexcept { return id_; }

    WinHandle(const WinHandle &) = delete;
    WinHandle &operator=(const WinHandle &) = delete;
};

class CDMHandle : public WinHandle {
    friend class WindowManager;
    friend class DLS;

    unsigned clu_id = 0;
    unsigned clu_handle = 0;

    CDMHandle() = default;
    CDMHandle(unsigned clu_id_, unsigned clu_handle_) noexcept :
        clu_id{clu_id_}, clu_handle{clu_handle_} {}

    ~CDMHandle() override = default;

public:
    int read(void *buf, unsigned n);
    int write(void *buf, unsigned n);
};

class SDMHandle : public WinHandle {
    friend class WindowManager;
    friend class StreamDeviceManager;
    
    unsigned stm_id;
    unsigned stm_handle;

    SDMHandle() = default;
    ~SDMHandle() override = default;

public:
    int read(void *buf, unsigned n);
    void regist(TCB *);
    void cancel(TCB *);
};

class ThreadHandle : public WinHandle {
};

class ScreenHandle : public WinHandle {
    friend class ScreenManager;

    unsigned scr_id = 0;
    explicit ScreenHandle(unsigned id): scr_id{id} {}

public:
    ~ScreenHandle() override;
    void flush();
};


#endif