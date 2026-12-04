#ifndef __kernel_SrvDevMgr_SDM_hpp
#define __kernel_SrvDevMgr_SDM_hpp

#include <interface/srvdev/stream.hpp>
#include <String>
#include <interface/wm/wh.hpp>
#include <HL/container>

/**
 * SDM (Stream Device Manager)：
 *
 * 只做"名字 → Stream"的路由。每个打开者的缓冲由 Stream 自己分配，
 * SDM 拿到它的 handle 存进 SDMHandle::stm_handle，读写都靠这个 handle。
 */
class StreamDeviceManager {
public:
    struct Entry {
        Stream *stream;
        unsigned id;
        String name;
    };

    rtl::list<Entry> space;
    unsigned id_count = 1;

    StreamDeviceManager();

    /**
     * 注册一个流服务。名字重复会被拒绝（先到先得）。
     */
    void regist(Stream *, String = String{});

    /**
     * 按名字打开：向 Stream 要一个 handle 挂到 SDMHandle 上。
     * 返回 false 表示没找到这个流，或 Stream 拒绝了 open。
     */
    bool open(SDMHandle &, String);

    /**
     * 关掉句柄在 Stream 上的那份缓冲。
     */
    void close(SDMHandle &);

    /**
     * 从窗口句柄读 n 个字节，返回实际读到的数量（0 = 现在没有数据）。
     */
    unsigned read(SDMHandle &, void *buf, unsigned n);
};

extern StreamDeviceManager *sdm;

#endif
