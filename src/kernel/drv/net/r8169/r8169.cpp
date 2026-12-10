#pragma GCC optimize("Os")
#include "r8169.hpp"

#include <interface/hardev/drvhead.hpp>
#include <drv/net/net.hpp>
#include <mdk/manager>
#include <port>
#include <stdio>

namespace {

// 单网卡：ISR 没有上下文参数，只能通过全局指针回指控制块。
r8169::R8169 *g_nic = nullptr;

constexpr u16 IntrEventMask =
    r8169::Intr_LinkChg | r8169::Intr_RxOverflow | r8169::Intr_RxFIFOOver |
    r8169::Intr_TxErr | r8169::Intr_TxOK | r8169::Intr_RxErr |
    r8169::Intr_RxOK;

inline void dma_barrier() { asm volatile ("mfence" ::: "memory"); }

u32 phys_of(const void *p) {
    return static_cast<u32>(reinterpret_cast<uintptr_t>(p));
}

// 从物理页池拿 n 页连续内存，清零后返回恒等映射下的地址。
// 失败返回 nullptr；物理页不足时 physicalpage::aloc 会抛异常，调用方接住。
void *take_pages(u32 n) {
    for (auto pkg : physicalpage.aloc(mem::PageNum{n}, true)) {
        if (static_cast<u64>(pkg.pages) < n) return nullptr;
        void *p = static_cast<void *>(pkg.base);
        if (!p) return nullptr;
        __builtin_memset(p, 0, static_cast<size_t>(n) * 4096u);
        return p;
    }
    return nullptr;
}

unsigned net_send_thunk(void *ctx, const void *buf, unsigned len) {
    return static_cast<r8169::R8169 *>(ctx)->send_frame(buf, len);
}

} // namespace

InsideModuleRecord PDevDrv head {
    ProgIFIndex::PCI_Network,
    pds::DeviceInfo::ClassType::network,
    [](pds::DeviceInfo *info) -> DeviceDriver *{
        return new r8169::R8169{*info};
    }
};

namespace r8169 {

R8169::R8169(pds::DeviceInfo &info):
cfg{static_cast<PCI_device_config *>(info.config)}, enumer{info.enumer} {
    if (!cfg) return;
    // 网络类里可能同时挂着有线 8136 和无线 4315，按 ID 认领自己的。
    if (cfg->vender_ID != 0x10EC || cfg->Device_ID != 0x8136) return;
    ok = true;
}

bool R8169::alloc_dma() {
    constexpr u32 rx_pages = (rx_num * rx_buf_size + 4095u) / 4096u;

    try {
        tx_ring = static_cast<TxDesc *>(take_pages(1));
        rx_ring = static_cast<RxDesc *>(take_pages(1));
        rx_area = static_cast<u8 *>(take_pages(rx_pages));
        tx_bounce = static_cast<u8 *>(take_pages(1));
    } catch (...) {
        return false;
    }

    if (!tx_ring || !rx_ring || !rx_area || !tx_bounce) return false;

    tx_ring_phys = phys_of(tx_ring);
    rx_ring_phys = phys_of(rx_ring);
    rx_area_phys = phys_of(rx_area);
    tx_bounce_phys = phys_of(tx_bounce);
    return true;
}

void R8169::init_rings() {
    for (u32 i = 0; i < tx_num; ++i) {
        tx_ring[i].opts1 = 0;
        tx_ring[i].opts2 = 0;
        tx_ring[i].addr_low = 0;
        tx_ring[i].addr_high = 0;
    }

    for (u32 i = 0; i < rx_num; ++i) {
        rx_ring[i].opts2 = 0;
        rx_ring[i].addr_low = rx_area_phys + i * rx_buf_size;
        rx_ring[i].addr_high = 0;
        // 交给网卡之前不能让它看到半截描述符。
        rx_ring[i].opts1 =
            DescOwn | ((i + 1 == rx_num) ? static_cast<u32>(RingEnd) : 0u) |
            rx_buf_size;
    }

    dma_barrier();
}

u32 R8169::csi_read(u16 addr) {
    wr32(CSIAR, (static_cast<u32>(addr) & 0x0fffu) | (0x0fu << 12));
    for (u32 i = 0; i < 1000; ++i) {
        if (rd32(CSIAR) & 0x80000000u) return rd32(CSIDR);
        io_wait();
    }
    return 0xffffffffu;
}

void R8169::csi_write(u16 addr, u32 value) {
    wr32(CSIDR, value);
    wr32(CSIAR, 0x80000000u |
                (static_cast<u32>(addr) & 0x0fffu) | (0x0fu << 12));
    for (u32 i = 0; i < 1000; ++i) {
        if (!(rd32(CSIAR) & 0x80000000u)) break;
        io_wait();
    }
}

u16 R8169::ephy_read(u8 reg) {
    wr32(EPHYAR, (static_cast<u32>(reg) & 0x1fu) << 16);
    for (u32 i = 0; i < 1000; ++i) {
        const u32 v = rd32(EPHYAR);
        if (v & 0x80000000u) return static_cast<u16>(v & 0xffffu);
        io_wait();
    }
    return 0xffffu;
}

void R8169::ephy_write(u8 reg, u16 value) {
    wr32(EPHYAR, 0x80000000u |
                ((static_cast<u32>(reg) & 0x1fu) << 16) | value);
    for (u32 i = 0; i < 1000; ++i) {
        if (!(rd32(EPHYAR) & 0x80000000u)) break;
        io_wait();
    }
}

u16 R8169::mdio_read(u8 reg) {
    wr32(PHYAR, (static_cast<u32>(reg) & 0x1fu) << 16);
    for (u32 i = 0; i < 1000; ++i) {
        const u32 v = rd32(PHYAR);
        if (v & 0x80000000u) return static_cast<u16>(v & 0xffffu);
        io_wait();
    }
    return 0xffffu;
}

void R8169::mdio_write(u8 reg, u16 value) {
    wr32(PHYAR, 0x80000000u |
                ((static_cast<u32>(reg) & 0x1fu) << 16) | value);
    for (u32 i = 0; i < 1000; ++i) {
        if (!(rd32(PHYAR) & 0x80000000u)) break;
        io_wait();
    }
}

void R8169::mdio_patch(u8 reg, u16 bits) {
    mdio_write(reg, static_cast<u16>(mdio_read(reg) | bits));
}

void R8169::phy_config_8102e() {
    // Linux 的 rtl8102e_hw_phy_config：先回 vendor 页，再打三个保留位，
    // 最后写 8102e 的模拟参数。8103e 同属 810x，沿用这一套。
    mdio_write(0x1f, 0x0000);
    mdio_patch(0x11, 1u << 12);
    mdio_patch(0x19, 1u << 13);
    mdio_patch(0x10, 1u << 15);

    mdio_write(0x1f, 0x0003);
    mdio_write(0x08, 0x441d);
    mdio_write(0x01, 0x9100);
    mdio_write(0x1f, 0x0000);
}

void R8169::phy_reset() {
    mdio_write(0x00, static_cast<u16>(mdio_read(0x00) | 0x8000u));
    for (u32 i = 0; i < 100; ++i) {
        if (!(mdio_read(0x00) & 0x8000u)) break;
        for (u32 j = 0; j < 1000; ++j) io_wait();   // ~1ms
    }
}

void R8169::phy_autoneg() {
    // 只广告 10/100：810x 是 Fast Ethernet，没有 1000M 控制寄存器。
    u16 adv = mdio_read(0x04);
    adv = static_cast<u16>(adv | 0x01e0u | 0x0400u | 0x0800u);
    mdio_write(0x04, adv);

    u16 g = mdio_read(0x09);
    g = static_cast<u16>(g & ~0x0300u);
    mdio_write(0x09, g);

    mdio_write(0x00, 0x1200u);   // AN enable + restart
}

void R8169::wait_link(u32 ms) {
    for (u32 i = 0; i < ms; ++i) {
        if (rd8(PHYstatus) & PHYstatus_LinkStatus) return;
        for (u32 j = 0; j < 1000; ++j) io_wait();   // ~1ms
    }
}

void R8169::chip_init_8102e() {
    // 810x 的 CSI 窗口：先放开，后面 Config 写入才生效。
    const u32 csi = csi_read(0x070c) & 0x00ffffffu;
    csi_write(0x070c, csi | 0x27000000u);

    if (mac_ver == 7) {
        wr8(DBG_REG, 1u << 4);   // FIX_NAK_1
        wr8(Config1, Config1_LEDS1 | Config1_LEDS0 | Config1_Speed_down |
                     Config1_MEMMAP | Config1_IOMAP | Config1_VPD |
                     Config1_PMEnable);
        wr8(Config3, rd8(Config3) & static_cast<u8>(~Config3_Beacon_en));

        const u8 c1 = rd8(Config1);
        if ((c1 & (Config1_LEDS0 | Config1_LEDS1)) ==
            (Config1_LEDS0 | Config1_LEDS1))
            wr8(Config1, c1 & static_cast<u8>(~Config1_LEDS0));

        wr16(CPlusCmd, rd16(CPlusCmd) & static_cast<u16>(~R810XQuirkMask));

        static const struct { u8 reg; u16 val; } ephy[] = {
            {0x01, 0x6e65}, {0x02, 0x091f}, {0x03, 0xc2f9}, {0x06, 0xafb5},
            {0x07, 0x0e00}, {0x19, 0xec80}, {0x01, 0x2e65}, {0x01, 0x6e65},
        };
        for (auto &e : ephy) ephy_write(e.reg, e.val);
    } else {
        wr8(Config1, Config1_MEMMAP | Config1_IOMAP | Config1_VPD |
                     Config1_PMEnable);
        wr8(Config3, rd8(Config3) & static_cast<u8>(~Config3_Beacon_en));
        wr16(CPlusCmd, rd16(CPlusCmd) & static_cast<u16>(~R810XQuirkMask));

        if (mac_ver == 8) ephy_write(0x03, 0xc2f9);
    }
}

void R8169::start_hw() {
    wr8(Cfg9346, Cfg9346_Unlock);

    wr8(EarlyTxThres, 0x3f);
    wr16(RxMaxSize, static_cast<u16>(rx_buf_size + 1));

    // Linux 的 cp_cmd 初始值就是 PCIMulRW|RxChkSum，再并上清过 quirk 的 CPlusCmd。
    wr16(CPlusCmd, static_cast<u16>(rd16(CPlusCmd) |
                                    CPlusCmd_PCIMulRW | CPlusCmd_RxChkSum));

    wr16(IntrMitigate, 0x0000);

    wr32(TxDescAddrHigh, 0);
    wr32(TxDescAddrLow, tx_ring_phys);
    wr32(RxDescAddrHigh, 0);
    wr32(RxDescAddrLow, rx_ring_phys);

    wr8(ChipCmd, CmdTxEnb | CmdRxEnb);

    wr32(RxConfig, RxConfigDefault | RxAcceptDefault |
                   (rd32(RxConfig) & RxConfigMask));
    wr32(TxConfig, (6u << 8) | (3u << 24));

    wr8(Cfg9346, Cfg9346_Lock);

    wr32(MAR0, 0);
    wr32(static_cast<u16>(MAR0 + 4), 0);

    // 再敲一次，和 Linux 的顺序一致；然后在开中断前清干净状态。
    wr8(ChipCmd, CmdTxEnb | CmdRxEnb);
    wr16(MultiIntr, static_cast<u16>(rd16(MultiIntr) & 0xf000u));

    wr16(IntrStatus, 0xffff);
    wr16(IntrMask, 0x0000);
}

void R8169::work() {
    if (!ok) return;

    // 打开 memory space + bus master。
    if (enumer) enumer->set_mod(cfg);

    // 8102E 的 MMIO 在 region 2（BAR2），而且是 64-bit BAR，BAR3 是高 32 位。
    u32 bar = cfg->BAR[2] & ~0x0fu;
    u32 bar_hi = cfg->BAR[3];
    if (!bar || (cfg->BAR[2] & 0x1u)) {
        bar = cfg->BAR[1] & ~0x0fu;
        bar_hi = 0;
    }
    if (!bar || bar_hi) {
        kout << "[r8169] bad MMIO BAR ";
        kout.hex(cfg->BAR[2]);
        kout << '\n';
        ok = false;
        return;
    }
    mmio = reinterpret_cast<volatile u8 *>(bar);

    // 软复位。
    wr16(IntrMask, 0x0000);
    wr8(ChipCmd, CmdReset);
    for (u32 i = 0; i < 100000u; ++i) {
        if (!(rd8(ChipCmd) & CmdReset)) break;
        io_wait();
    }
    if (rd8(ChipCmd) & CmdReset) {
        kout << "[r8169] reset stuck\n";
        ok = false;
        return;
    }

    for (u32 i = 0; i < 6; ++i)
        mac[i] = rd8(static_cast<u16>(MAC0 + i));

    // TxConfig 的高位在复位后仍保留芯片版本。
    // 2.6.32 用 0x7cf00000 细分 VER_07/08/09；但 8103e 会报 0x24b/0x34b，
    // 低 3 位被细分掩码当成“没匹配”。现代 r8169 用 0x7c8 的粗掩码，
    // 这里照做：先按 0x348/0x248 归到 810x，再用低 3 位区分 07/08/09。
    txcfg_raw = rd32(TxConfig);
    const u32 tv = txcfg_raw & 0x7c800000u;
    if (tv == 0x34800000u || tv == 0x24800000u) {
        const u32 fine = (txcfg_raw >> 20) & 0x7u;
        mac_ver = (fine == 0) ? 7 : (fine == 1) ? 8 : 9;
    } else {
        mac_ver = 0;
    }

    if (!alloc_dma()) {
        kout << "[r8169] dma alloc failed\n";
        ok = false;
        return;
    }

    init_rings();
    chip_init_8102e();

    // PHY 必须在 MAC 启动前配好：Linux 在 init_one 里做 init_phy，
    // 再在 open 里做 hw_start。不做 auto-neg，PHY 会一直 link down。
    phy_config_8102e();
    phy_reset();
    phy_autoneg();

    start_hw();
    wait_link(2000);

    link_up = (rd8(PHYstatus) & PHYstatus_LinkStatus) ? 1 : 0;

    irq_line = cfg->Interrupt_line;
    const bool irq_usable =
        (irq_line >= 5 && irq_line <= 11) || irq_line == 13;

    // 先把二层出口挂上，再开 IntrMask；否则第一个 RX 中断进来时 net 还没就绪。
    net::attach(net::Device{this, &net_send_thunk}, mac);

    kout << "[net] ip=";
    for (u32 i = 0; i < 4; ++i) {
        if (i) kout << '.';
        kout << static_cast<u16>(net::local_ip()[i]);
    }
    kout << "/24\n";

    if (irq_usable) {
        g_nic = this;
        interrupt_distributor.reg_irq(
            &r8169_irq_entry, static_cast<IRQ>(irq_line)
        );
        interrupt_distributor.unmask(static_cast<IRQ>(irq_line));

        wr16(IntrStatus, 0xffff);
        wr16(IntrMask, IntrEventMask);
        irq_ok = true;
    } else {
        wr16(IntrStatus, 0xffff);
        wr16(IntrMask, 0x0000);
    }

    present = true;

    try {
        krnlobjmgr.append(new R8169Port{*this});
    } catch (...) {
        kout << "[r8169] port alloc failed\n";
    }

    kout << "[r8169] bar=";
    kout.hex(bar);
    kout << " irq=";
    kout.hex(static_cast<u16>(irq_line));
    kout << " ver=";
    kout.hex(static_cast<u16>(mac_ver));
    kout << " txcfg=";
    kout.hex(txcfg_raw);
    kout << " rev=";
    kout.hex(static_cast<u16>(cfg->Revision_ID));
    kout << '\n';

    kout << "[r8169] mac=";
    for (u32 i = 0; i < 6; ++i) {
        if (i) kout << ':';
        kout.hex(mac[i]);
    }
    kout << " link=";
    kout << (link_up ? "up" : "down");
    kout << " phy=";
    kout.hex(static_cast<u16>(rd8(PHYstatus)));
    kout << (irq_ok ? " irq-on" : " polled");
    kout << '\n';
}

void R8169::isr() {
    const u16 st = rd16(IntrStatus);
    if (st == 0 || st == 0xffffu) return;

    wr16(IntrStatus, st);   // 写 1 清
    irq_count = irq_count + 1;

    if (st & Intr_LinkChg)
        link_up = (rd8(PHYstatus) & PHYstatus_LinkStatus) ? 1 : 0;
    if (st & Intr_RxOK)
        rx_irq_count = rx_irq_count + 1;
    if (st & (Intr_RxErr | Intr_RxOverflow | Intr_RxFIFOOver))
        rx_errors = rx_errors + 1;
    if (st & Intr_TxErr)
        tx_errors = tx_errors + 1;

    // 中断里直接把收到的帧喂给最小 ARP/ICMP 栈。
    if (st & (Intr_RxOK | Intr_RxErr | Intr_RxOverflow | Intr_RxFIFOOver))
        net_pump();
}

void R8169::rearm_rx(u32 entry) {
    rx_ring[entry].opts2 = 0;
    rx_ring[entry].opts1 =
        DescOwn | ((entry + 1 == rx_num) ? static_cast<u32>(RingEnd) : 0u) |
        rx_buf_size;
}

void R8169::net_pump() {
    if (!net::attached()) return;

    // 一次最多清 32 帧，剩下的等下一次 RX 中断。
    for (u32 n = 0; n < 32; ++n) {
        const unsigned len = recv_frame(rx_scratch, sizeof rx_scratch);
        if (!len) break;
        net::input(rx_scratch, len);
    }
}

unsigned R8169::send_frame(const void *buf, unsigned len) {
    if (!ok || !present || tx_broken || !buf) return 0;
    if (len < 14 || len > max_frame) return 0;

    __builtin_memcpy(tx_bounce, buf, len);

    const u32 entry = cur_tx % tx_num;

    dma_barrier();
    tx_ring[entry].addr_low = tx_bounce_phys;
    tx_ring[entry].addr_high = 0;
    tx_ring[entry].opts2 = 0;
    dma_barrier();
    tx_ring[entry].opts1 =
        DescOwn | FirstFrag | LastFrag | len |
        (((entry + 1) == tx_num) ? static_cast<u32>(RingEnd) : 0u);
    dma_barrier();

    wr8(TxPoll, 0x40);   // NPQ

    for (u32 spin = 0; spin < 200000u; ++spin) {
        if (!(tx_ring[entry].opts1 & DescOwn)) {
            ++cur_tx;
            return len;
        }
        io_wait();
    }

    // 描述符还归网卡所有就不能复用；标记坏掉，后续发送直接拒绝。
    tx_broken = true;
    tx_errors = tx_errors + 1;
    return 0;
}

unsigned R8169::recv_frame(void *buf, unsigned cap) {
    if (!ok || !present || !buf || !cap) return 0;

    for (u32 n = 0; n < rx_num; ++n) {
        const u32 entry = cur_rx % rx_num;
        RxDesc &d = rx_ring[entry];

        dma_barrier();
        const u32 st = d.opts1;
        if (st & DescOwn) break;

        const u32 framesz = st & 0x1fffu;
        const bool bad =
            (st & (RxRES | RxRWT | RxRUNT | RxCRC | RxFOVF)) != 0;
        u32 copy = 0;

        if (!bad && framesz > 4) {
            copy = framesz - 4;
            if (copy > rx_buf_size) copy = rx_buf_size;
            if (copy > cap) copy = cap;
            __builtin_memcpy(buf, rx_area + entry * rx_buf_size, copy);
            rx_packets = rx_packets + 1;
        } else if (bad) {
            rx_errors = rx_errors + 1;
        }

        rearm_rx(entry);
        dma_barrier();
        ++cur_rx;

        if (copy) return copy;
    }
    return 0;
}

void R8169::off() {
    net::detach();

    if (mmio) {
        wr16(IntrMask, 0x0000);
        wr16(IntrStatus, 0xffff);
        wr8(ChipCmd, 0x00);
    }
    if (irq_ok) {
        g_nic = nullptr;
        irq_ok = false;
    }
    present = false;
}

} // namespace r8169

extern "C" void r8169_irq_c() {
    if (g_nic) g_nic->isr();
}
