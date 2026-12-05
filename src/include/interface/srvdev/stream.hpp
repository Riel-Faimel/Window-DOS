#ifndef __include_interface_srvdev_stream_hpp
#define __include_interface_srvdev_stream_hpp

#include <global/type.hpp>
#include <string>

class Stream {
public:
    virtual ~Stream() = default;

    virtual unsigned open(String) = 0;
    virtual unsigned close(unsigned) = 0;
    /**
     * send/get(buf, handle, bytes num)
     *
     * get 返回实际读到的字节数（0 = 现在没有数据）。
     */
    virtual unsigned send(void *, unsigned, unsigned) = 0;
    virtual unsigned get(void *, unsigned, unsigned) = 0;

    virtual void control() = 0;
    virtual void status() = 0;
};

#endif