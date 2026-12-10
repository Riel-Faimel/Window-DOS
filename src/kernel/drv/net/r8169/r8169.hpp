#ifndef __kernel_drv_net_r8169_r8169_hpp
#define __kernel_drv_net_r8169_r8169_hpp

#include <global/type.hpp>
#include <interface/hardev/device.hpp>
#include <interface/knlobj/knlobj.hpp>
#include <drv/bus/PCI/pci.hpp>

namespace r8169 {

// RTL8102E/8103E（10EC:8136）寄存器偏移，取自 Linux 2.6.32 r8169.c。
enum : u16 {
    MAC0            = 0x00,
    MAR0            = 0x08,
    TxDescAddrLow   = 0x20,
    TxDescAddrHigh  = 0x24,
    ChipCmd         = 0x37,
    TxPoll          = 0x38,
    IntrMask        = 0x3c,
    IntrStatus      = 0x3e,
    TxConfig        = 0x40,
    RxConfig        = 0x44,
    Cfg9346         = 0x50,
    Config1         = 0x52,
    Config3         = 0x54,
    MultiIntr       = 0x5c,
    PHYAR           = 0x60,
    CSIDR           = 0x64,
    CSIAR           = 0x68,
    PHYstatus       = 0x6c,
    EPHYAR          = 0x80,
    DBG_REG         = 0xd1,
    RxMaxSize       = 0xda,
    CPlusCmd        = 0xe0,
    IntrMitigate    = 0xe2,
    RxDescAddrLow   = 0xe4,
    RxDescAddrHigh  = 0xe8,
    EarlyTxThres    = 0xec,
};

// IntrStatus（0x3E），写 1 清。
enum : u16 {
    Intr_SYSErr       = 0x8000,
    Intr_PCSTimeout   = 0x4000,
    Intr_SWInt        = 0x0100,
    Intr_TxDescUnavail= 0x0080,
    Intr_RxFIFOOver   = 0x0040,
    Intr_LinkChg      = 0x0020,
    Intr_RxOverflow   = 0x0010,
    Intr_TxErr        = 0x0008,
    Intr_TxOK         = 0x0004,
    Intr_RxErr        = 0x0002,
    Intr_RxOK         = 0x0001,
};

// ChipCmd（0x37）
enum : u8 {
    CmdReset    = 0x10,
    CmdRxEnb    = 0x08,
    CmdTxEnb    = 0x04,
    CmdRxBufEmpty = 0x01,
};

// Cfg9346（0x50）
enum : u8 {
    Cfg9346_Lock   = 0x00,
    Cfg9346_Unlock = 0xc0,
};

// Config1（0x52）
enum : u8 {
    Config1_LEDS1      = 1 << 7,
    Config1_LEDS0      = 1 << 6,
    Config1_MSIEnable  = 1 << 5,
    Config1_Speed_down = 1 << 4,
    Config1_MEMMAP     = 1 << 3,
    Config1_IOMAP      = 1 << 2,
    Config1_VPD        = 1 << 1,
    Config1_PMEnable   = 1 << 0,
};

// Config3（0x54）
enum : u8 {
    Config3_Beacon_en = 1 << 0,
};

// CPlusCmd（0xE0）
enum : u16 {
    CPlusCmd_EnableBist      = 1 << 15,
    CPlusCmd_Mac_dbgo_oe     = 1 << 14,
    CPlusCmd_Force_half_dup  = 1 << 12,
    CPlusCmd_Force_rxflow_en = 1 << 11,
    CPlusCmd_Force_txflow_en = 1 << 10,
    CPlusCmd_Cxpl_dbg_sel    = 1 << 9,
    CPlusCmd_ASF             = 1 << 8,
    CPlusCmd_PktCntrDisable  = 1 << 7,
    CPlusCmd_RxVlan          = 1 << 6,
    CPlusCmd_RxChkSum        = 1 << 5,
    CPlusCmd_PCIDAC          = 1 << 4,
    CPlusCmd_PCIMulRW        = 1 << 3,
};

// PHYstatus（0x6C）
enum : u8 {
    PHYstatus_LinkStatus = 0x02,
    PHYstatus_FullDup    = 0x01,
    PHYstatus_100bps     = 0x08,
    PHYstatus_10bps      = 0x04,
};

// 描述符 opts1 状态位。
enum : u32 {
    DescOwn   = 1u << 31,
    RingEnd   = 1u << 30,
    FirstFrag = 1u << 29,
    LastFrag  = 1u << 28,

    // Rx 私有错误位
    RxFOVF = 1u << 23,
    RxRWT  = 1u << 22,
    RxRES  = 1u << 21,
    RxRUNT = 1u << 20,
    RxCRC  = 1u << 19,
};

// 8102E 的 RxConfig 保留位掩码和默认 DMA/FIFO 配置。
static constexpr u32 RxConfigMask = 0xff7e1880u;
static constexpr u32 RxConfigDefault = (7u << 13) | (6u << 8);
// Rx 过滤：广播 + 本机 MAC（和 Linux 默认的非混杂模式一致）。
static constexpr u32 RxAcceptDefault = 0x08u | 0x02u;
static constexpr u32 R810XQuirkMask = 0xdf98u;

#pragma pack(push, 1)
struct TxDesc {
    volatile u32 opts1;
    volatile u32 opts2;
    volatile u32 addr_low;
    volatile u32 addr_high;
};

struct RxDesc {
    volatile u32 opts1;
    volatile u32 opts2;
    volatile u32 addr_low;
    volatile u32 addr_high;
};
#pragma pack(pop)

static_assert(sizeof(TxDesc) == 16, "RTL8169 TxDesc must be 16 bytes");
static_assert(sizeof(RxDesc) == 16, "RTL8169 RxDesc must be 16 bytes");

class R8169Port;

/**
 * RTL8102E/8103E 控制块。
 *
 * 只做裸帧收发：不做校验和卸载、不做 VLAN、不做中断聚合。
 * 描述符环和包缓冲都拿物理页（内核 4GB 恒等映射），地址可以直接给网卡。
 */
class R8169 final : public DeviceDriver {
public:
    static constexpr u32 tx_num = 64;
    static constexpr u32 rx_num = 64;
    static constexpr u32 rx_buf_size = 1536;
    static constexpr u32 max_frame = 1518;

    explicit R8169(pds::DeviceInfo &info);
    ~R8169() override = default;

    void work() override;
    void off() override;

    // 中断入口最终走到这里（由 r8169_irq_c 调用）。
    void isr();

    // FramePort 的实际实现。
    unsigned send_frame(const void *buf, unsigned len);
    unsigned recv_frame(void *buf, unsigned cap);

private:
    PCI_device_config *cfg = nullptr;
    Enumerator *enumer = nullptr;

    volatile u8 *mmio = nullptr;

    TxDesc *tx_ring = nullptr;
    RxDesc *rx_ring = nullptr;
    u8 *rx_area = nullptr;
    u8 *tx_bounce = nullptr;

    u32 tx_ring_phys = 0;
    u32 rx_ring_phys = 0;
    u32 rx_area_phys = 0;
    u32 tx_bounce_phys = 0;

    u8 mac[6]{};
    u8 irq_line = 0;
    u8 mac_ver = 0;
    u32 txcfg_raw = 0;

    bool ok = false;
    bool present = false;
    bool irq_ok = false;
    bool tx_broken = false;

    u32 cur_tx = 0;
    u32 cur_rx = 0;

    volatile u32 irq_count = 0;
    volatile u32 rx_irq_count = 0;
    volatile u32 rx_packets = 0;
    volatile u32 rx_errors = 0;
    volatile u32 tx_errors = 0;
    volatile u8 link_up = 0;

    // ISR 里收包用的暂存区；单网卡、单上下文，不需要再分配。
    u8 rx_scratch[1600]{};

    u8 rd8(u16 off) const { return *reinterpret_cast<volatile u8 *>(mmio + off); }
    u16 rd16(u16 off) const { return *reinterpret_cast<volatile u16 *>(mmio + off); }
    u32 rd32(u16 off) const { return *reinterpret_cast<volatile u32 *>(mmio + off); }

    void wr8(u16 off, u8 val) { *reinterpret_cast<volatile u8 *>(mmio + off) = val; }
    void wr16(u16 off, u16 val) { *reinterpret_cast<volatile u16 *>(mmio + off) = val; }
    void wr32(u16 off, u32 val) { *reinterpret_cast<volatile u32 *>(mmio + off) = val; }

    bool alloc_dma();
    void init_rings();
    void chip_init_8102e();
    void start_hw();
    void rearm_rx(u32 entry);
    void net_pump();

    u32 csi_read(u16 addr);
    void csi_write(u16 addr, u32 value);
    u16 ephy_read(u8 reg);
    void ephy_write(u8 reg, u16 value);

    // MII/PHY（PHYAR 0x60），和 EPHY（EPHYAR 0x80）不是一回事。
    u16 mdio_read(u8 reg);
    void mdio_write(u8 reg, u16 value);
    void mdio_patch(u8 reg, u16 bits);
    void phy_config_8102e();
    void phy_reset();
    void phy_autoneg();
    void wait_link(u32 ms);
};

class R8169Port final : public FramePort {
    R8169 &ctl;
public:
    explicit R8169Port(R8169 &ctl_): ctl{ctl_} {}
    ~R8169Port() override = default;

    unsigned send(void *buf, unsigned, unsigned bytes) override {
        return ctl.send_frame(buf, bytes);
    }
    unsigned recv(void *buf, unsigned, unsigned bytes) override {
        return ctl.recv_frame(buf, bytes);
    }
};

} // namespace r8169

extern "C" void r8169_irq_entry();

#endif
