#ifndef __kernel_drv_net_net_hpp
#define __kernel_drv_net_net_hpp

#include <global/type.hpp>

namespace netcfg {
// 测试用静态地址。宿主机需要能 ping 到这个地址：
//   - 直连：给宿主机网卡配一个同网段地址，例如 192.168.1.2/24；
//   - 经路由器：路由器 LAN 网段是 192.168.1.0/24 时直接 ping；
//   - 其它网段：改这里的 ip，或给宿主机网卡加一个 192.168.1.2/24 别名。
constexpr u8 ip[4]   = {192, 168, 1, 50};
constexpr u8 mask[4] = {255, 255, 255, 0};
}

namespace net {

struct Device {
    void *ctx = nullptr;
    unsigned (*send)(void *ctx, const void *frame, unsigned len) = nullptr;
};

// 注册/注销二层出口；mac 是网卡自己的 6 字节地址。
void attach(Device dev, const u8 mac[6]);
void detach();
bool attached();

// 处理一帧完整以太网（不含 FCS）。中断上下文也可调用。
void input(const void *frame, unsigned len);

const u8 *local_ip();
const u8 *local_mac();

}

#endif
