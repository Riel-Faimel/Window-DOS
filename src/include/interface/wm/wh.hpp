#ifndef __include_interface_wh_hpp
#define __include_interface_wh_hpp

#include <global/type.hpp>

class WinHandle {
    friend class WindowManager;
    void *id_ = nullptr;

protected:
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
    int write(const void *buf, unsigned n);
};

class Stream;

class SDMHandle : public WinHandle {
    friend class WindowManager;
    friend class StreamDeviceManager;
    unsigned stm_id;

    SDMHandle() = default;
    ~SDMHandle() override = default;

public:
    int read(void *buf, unsigned n);
};


#endif