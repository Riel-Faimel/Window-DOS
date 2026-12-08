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

    rtl::list<Entry> space {};
    unsigned id_count {1};

    StreamDeviceManager() noexcept = default;

    void regist(Stream *, String = String{});

    bool open(SDMHandle &, String);
    void close(SDMHandle &);

    /**
     * 从窗口句柄读 n 个字节，返回实际读到的数量（0 = 现在没有数据）。
     */
    unsigned read(SDMHandle &, void *buf, unsigned n);

    /**
     * 把等待数据的线程登记到句柄背后的 IntStream 上 / 撤销登记。
     * 背后的流不是 IntStream 时什么也不做。
     */
    void regist(SDMHandle &, TCB *);
    void cancel(SDMHandle &, TCB *);
};

extern StreamDeviceManager sdm;

#endif
