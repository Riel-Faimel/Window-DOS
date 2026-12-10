#include "net.hpp"

// 最小 ARP + ICMP 回显应答。
// 目的只有一个：让宿主机能 ping 通这块 RTL8102E，验证 TX/RX/中断链路。
// 不做 IP 分片、不做路由、不做 DHCP；只认 netcfg::ip 这一个地址。

namespace {

net::Device g_dev{};
u8 g_mac[6]{};
bool g_ready = false;
u8 g_tx[1600];
u16 g_ip_id = 0x4c4d;

u16 rd16be(const u8 *p) {
    return static_cast<u16>((static_cast<u16>(p[0]) << 8) | p[1]);
}

void wr16be(u8 *p, u16 v) {
    p[0] = static_cast<u8>(v >> 8);
    p[1] = static_cast<u8>(v);
}

bool same(const u8 *a, const u8 *b, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

u16 checksum(const u8 *p, unsigned len) {
    u32 sum = 0;
    while (len > 1) {
        sum += rd16be(p);
        p += 2;
        len -= 2;
    }
    if (len) sum += static_cast<u16>(static_cast<u16>(p[0]) << 8);
    while (sum >> 16) sum = (sum & 0xffffu) + (sum >> 16);
    return static_cast<u16>(~sum);
}

// 发一帧，顺手补到以太网最小长度 60（不含 FCS）。
unsigned emit(unsigned len) {
    if (!g_dev.send) return 0;
    if (len < 60) {
        for (unsigned i = len; i < 60; ++i) g_tx[i] = 0;
        len = 60;
    }
    return g_dev.send(g_dev.ctx, g_tx, len);
}

void arp_input(const u8 *f, unsigned len) {
    if (len < 14 + 28) return;
    const u8 *a = f + 14;

    if (rd16be(a) != 1 || rd16be(a + 2) != 0x0800) return;
    if (a[4] != 6 || a[5] != 4) return;
    if (rd16be(a + 6) != 1) return;                 // request
    if (!same(a + 24, netcfg::ip, 4)) return;        // target IP 是我们

    u8 *o = g_tx;
    for (unsigned i = 0; i < 6; ++i) o[i] = f[6 + i];       // dst = 请求方
    for (unsigned i = 0; i < 6; ++i) o[6 + i] = g_mac[i];   // src = 我们
    wr16be(o + 12, 0x0806);

    u8 *r = o + 14;
    wr16be(r + 0, 1);
    wr16be(r + 2, 0x0800);
    r[4] = 6;
    r[5] = 4;
    wr16be(r + 6, 2);                                        // reply
    for (unsigned i = 0; i < 6; ++i) r[8 + i] = g_mac[i];   // sha
    for (unsigned i = 0; i < 4; ++i) r[14 + i] = netcfg::ip[i]; // spa
    for (unsigned i = 0; i < 6; ++i) r[18 + i] = a[8 + i];  // tha
    for (unsigned i = 0; i < 4; ++i) r[24 + i] = a[14 + i]; // tpa

    emit(14 + 28);
}

void ip_input(const u8 *f, unsigned len) {
    if (len < 14 + 20) return;
    const u8 *ip = f + 14;

    if ((ip[0] >> 4) != 4) return;
    const unsigned ihl = static_cast<unsigned>(ip[0] & 0x0fu) * 4u;
    if (ihl < 20) return;

    const unsigned total = rd16be(ip + 2);
    if (total < ihl || len < 14 + total) return;

    if (ip[9] != 1) return;                          // ICMP
    if (!same(ip + 16, netcfg::ip, 4)) return;       // 目的 IP 是我们

    const u8 *icmp = ip + ihl;
    const unsigned icmp_len = total - ihl;
    if (icmp_len < 8 || icmp[0] != 8 || icmp[1] != 0) return;   // echo request

    const unsigned payload = icmp_len - 8;
    if (14 + 20 + 8 + payload > sizeof(g_tx)) return;

    u8 *o = g_tx;
    for (unsigned i = 0; i < 6; ++i) o[i] = f[6 + i];
    for (unsigned i = 0; i < 6; ++i) o[6 + i] = g_mac[i];
    wr16be(o + 12, 0x0800);

    u8 *r = o + 14;
    r[0] = 0x45;
    r[1] = 0;
    wr16be(r + 2, static_cast<u16>(20 + 8 + payload));
    wr16be(r + 4, g_ip_id++);
    wr16be(r + 6, 0);
    r[8] = 64;
    r[9] = 1;
    wr16be(r + 10, 0);
    for (unsigned i = 0; i < 4; ++i) r[12 + i] = netcfg::ip[i];   // src
    for (unsigned i = 0; i < 4; ++i) r[16 + i] = ip[12 + i];      // dst = 请求方
    wr16be(r + 10, checksum(r, 20));

    u8 *c = r + 20;
    for (unsigned i = 0; i < 8 + payload; ++i) c[i] = icmp[i];
    c[0] = 0;                                       // echo reply
    c[1] = 0;
    wr16be(c + 2, 0);
    wr16be(c + 2, checksum(c, 8 + payload));

    emit(14 + 20 + 8 + payload);
}

} // namespace

void net::attach(Device dev, const u8 mac[6]) {
    g_dev = dev;
    for (unsigned i = 0; i < 6; ++i) g_mac[i] = mac ? mac[i] : 0;
    g_ready = true;
}

void net::detach() {
    g_ready = false;
    g_dev.send = nullptr;
}

bool net::attached() { return g_ready && g_dev.send; }

void net::input(const void *frame, unsigned len) {
    if (!attached() || !frame || len < 14) return;

    const u8 *f = static_cast<const u8 *>(frame);
    const u16 type = rd16be(f + 12);

    if (type == 0x0806) arp_input(f, len);
    else if (type == 0x0800) ip_input(f, len);
}

const u8 *net::local_ip() { return netcfg::ip; }
const u8 *net::local_mac() { return g_mac; }
