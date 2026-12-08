#ifndef __include_interface_srvdev_stream_hpp
#define __include_interface_srvdev_stream_hpp

#include <global/type.hpp>
#include <interface/exec/TCB.hpp>
#include "device.hpp"
#include <String>

class Stream : public DeviceControl {
public:
    virtual ~Stream() = default;

    virtual unsigned open(String) = 0;
    virtual unsigned close(unsigned) = 0;
};

class IStream : public Stream {
public:
    virtual ~IStream() = default;
    /**
     * get(buf, handle, bytes num), return bytes handled
     */
    virtual unsigned get(void *, unsigned, unsigned) = 0;
};

class IntStream : public IStream {
public:
    virtual ~IntStream() = default;

    virtual void dispatch() = 0;
    virtual void regist(TCB *) = 0;
    virtual void cancel(TCB *) = 0;
};

class OStream : public Stream {
public:
    virtual unsigned send(void *, unsigned, unsigned) = 0;
};

/**
 * IntStream 一次事件携带的数据批次。
 */
struct IntEvent {
    void *req;
    unsigned len;
    unsigned char data[8];
};

#endif