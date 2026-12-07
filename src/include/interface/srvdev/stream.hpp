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

/*
 * 能力接口暂时用非虚继承：内核自带的 __dynamic_cast 只支持非虚基类
 * （src/lib/cppstdlib/rtti.cpp）。将来 C 方案（补虚基类支持）落地后，
 * 这里再改回 virtual，以支持一个对象同时实现多种能力。
 */
class IStream : public Stream {
public:
    virtual ~IStream() = default;
    /**
     * get(buf, handle, bytes num), return bytes handled
     */
    virtual unsigned get(void *, unsigned, unsigned) = 0;
};

class IntStream : public Stream {
public:
    virtual ~IntStream() = default;

    virtual void regist(TCB *) = 0;
    virtual void cancel(TCB *) = 0;
};

class OStream : public Stream {
public:
    virtual unsigned send(void *, unsigned, unsigned) = 0;
};

/**
 * IntStream 一次事件携带的数据批次。
 *
 * req 是流从等待者 TCB 上取走的、不透明的待完成请求，worker 认它；
 * data/len 是这次事件已经解码好的字节。流在事件上下文里分配并填充，
 * worker 投递完负责释放。
 */
struct IntEvent {
    void *req;
    unsigned len;
    unsigned char data[8];
};

#endif