#pragma GCC optimize("Os")
#include "_pci.hpp"

InsideModuleRecord EnumerMod head { []() -> Enumerator *{ return new PCI_space{}; } };

pds::DeviceInfo *PCI_space::construc(PCI_device_config &pcf, PCI_space *enumer) {
    auto re = new pds::DeviceInfo{
        .progif = ProgIFIndex{0},
        .bus = id,
        .cls = pds::DeviceInfo::ClassType::nul, 
        .device = pds::DeviceInfo::DeviceType{0}, 

        .config = &pcf,
        .enumer = enumer 
    };
    switch (pcf.class_code){
    case StorageController: {
        re->cls = pds::DeviceInfo::ClassType::storage;
        switch (pcf.subclass_code) {
        case SCSIBus: {} break;
        case IDE: {
            // let PCI native support ISA
            //re->device = dev_hash(pcf.vender_ID, pcf.Device_ID, pcf.Revision_ID);
            re->progif = ProgIFIndex::PCI_IDE;
        } break;
        case FloppyDisk: {} break;
        case RAID: {} break;
        case ATA: {} break;
        case SATA: {
            //re->device = DeviceType{_GM_DeviceType_SATA};
            if (pcf.prog_interface == SATApi_AHCI || true) {
                re->progif = ProgIFIndex::PCI_AHCI;
            } else {
                re->progif = ProgIFIndex::PCI_IDE;
            }
        } break;
        default: {} break;
        } 
    } break;
    case NetworkController: {
        re->cls = pds::DeviceInfo::ClassType::network;
        // 网络类统一归到 PCI_Network；具体是哪颗 NIC 由驱动在 work() 里
        // 按 vendor/device 认领（本机同时有有线 10EC:8136 和无线 14E4:4315）。
        re->progif = ProgIFIndex::PCI_Network;
        switch (pcf.subclass_code){
        case 0x00: {} break;
        default: {} break;
        }
    } break;
    case DisplayController: {
        re->cls = pds::DeviceInfo::ClassType::graph;
        // 只有 VGA compatible（prog-if 0）才给专用 progid；
        // XGA(0x01) / other(0x80) 保持 progif=0，不绑定驱动。
        if (pcf.subclass_code == DisplayVGA && pcf.prog_interface == Displaypi_VGA) {
            re->progif = ProgIFIndex::PCI_Display;
        }
    } break;
    case MultiMediaController: {} break;
    case MemoryController: {} break;
    case Bridge: { ; } break;
    case SerialBusController: {} break;
    default: {} break;
    }
    return re;
}

PCI_space::PCI_space():progif_num{} {};

void PCI_space::probe(){
    for (u8 &b : bus_seen) b = 0;
    pci_scan_bus(0, 0);

    kout << "[PCI] -probe " << (u16)config.get_size() << " Devices\n";
    // 用引用遍历：DeviceInfo::config 要指向列表里的元素，而不是循环临时量。
    LocalDebugInfo(
    unsigned storage_n = 0;
    size_t i = 0;
    )
    for (auto &dev : config) {
        LocalDebugInfo(
        if (dev.class_code == StorageController && i < addr_l.get_size()) {
            auto &a = addr_l[i];
            storage_n++;
            // 每个存储控制器一行：地址、class/subclass/progif、BAR5、命令寄存器。
            // 物理机 AHCI 找不到时，先看这一行有没有出现。
            kout << "[PCI] st ";
            kout.hex((u8)a.bus); kout << ':';
            kout.hex((u8)a.dev); kout << '.';
            kout.hex((u8)a.func);
            kout << ' ';
            kout.hex((u16)dev.vender_ID); kout << ':';
            kout.hex((u16)dev.Device_ID);
            kout << " cc=";
            kout.hex(dev.class_code);
            kout.hex(dev.subclass_code);
            kout.hex(dev.prog_interface);
            kout << " bar="; kout.hex(dev.BAR[5]);
            kout << " cmd="; kout.hex(dev.Command);
            kout << '\n';
        }
        ++i;
        )
        pdevspace.append(construc(dev, this));
    }
    LocalDebugInfo(if (!storage_n) kout << "[PCI] no storage class device\n";)
}

inline void PCI_space::pci_lookfor_addr(int bus, int dev, int func, int reg){
    unsigned int addr = (1<<31)|(bus<<16)|(dev<<11)|(func<<8)|(reg&0xFC);
    outl(addr, PCI_address);
}

// 保留 io_wait()：PCI 规范不要求地址/数据周期之间插等待，但个别老芯片组
// 背靠背访问会回残值，残值会被当成"设备存在"进而读出垃圾 BAR。
// 枚举的大头在总线扫描（8539 -> 144 次），这里省下的 1/3 端口操作不值得冒险。
inline unsigned int PCI_space::pci_read(int bus, int dev, int func, int reg){
    pci_lookfor_addr(bus, dev, func, reg);
    io_wait();
    return inl(PCI_data);
}

inline void PCI_space::pci_write(int bus, int dev, int func, int reg, unsigned val){
    pci_lookfor_addr(bus, dev, func, reg);
    io_wait();
    outl(val, PCI_data);
    io_wait();
}

// 读 vendor:device。返回 false 表示这个 function 不存在：
// 0xFFFFFFFF 是总线悬空，0x0000FFFF / 0xFFFF0000 是只回了半边的残值。
// 有的芯片组在配置周期没完成时会回送 0xFFFF0001，等一拍再问。
bool PCI_space::pci_read_id(int bus, int dev, int func, unsigned &id){
    for (int retry = 0; retry <= 0x80; retry++) {
        id = pci_read(bus, dev, func, 0);
        if (id != 0xffff0001) return id != 0xffffffff && id != 0x00000000 &&
                                   id != 0x0000ffff && id != 0xffff0000;
        io_wait();
    }
    return false;   // 一直忙，当作没这个设备
}

// 读走一个 function 的 64 字节标准头。dword0 由调用方传入，省一次配置周期。
void PCI_space::pci_read_config(int bus, int dev, int func, unsigned id){
    PCI_device_config cfg = {};
    reinterpret_cast<unsigned *>(&cfg)[0] = id;
    for(int i = 1;i < 16;i++){
        reinterpret_cast<unsigned *>(&cfg)[i] = pci_read(bus, dev, func, i*4);
    }
    config.append(cfg);
    addr_l.append(PCI_addr{(u8)bus, (u8)dev, (u8)func});

    LocalDebugInfo(
        kout << "[PCI] ";
        kout.hex((u8)bus); kout << ':';
        kout.hex((u8)dev); kout << '.';
        kout.hex((u8)func);
        kout << " VEN:DEV ";
        kout.hex((u16)cfg.vender_ID); kout << ':';
        kout.hex((u16)cfg.Device_ID);
        kout << " rev "; kout.hex(cfg.Revision_ID);
        kout << " cls "; kout.hex(cfg.class_code);
        kout.hex(cfg.subclass_code);
        kout.hex(cfg.prog_interface);
        kout << '\n';
    )
}

// 桥的 secondary bus 号在 0x19，正好是 BAR[2] 的次字节；
// 顺着它下钻，就不用把 256 条总线全扫一遍。
// 注意先取值再递归：递归会往 config 里继续追加元素。
void PCI_space::pci_follow_bridge(PCI_device_config &cfg, int depth){
    u8 type = cfg.Header_type & 0x7F;
    if (type != 0x01 && type != 0x02) return;   // PCI-PCI / CardBus 桥
    int secondary = (cfg.BAR[2] >> 8) & 0xFF;
    if (secondary) pci_scan_bus(secondary, depth + 1);
}

void PCI_space::pci_scan_bus(int bus, int depth){
    if (depth > 8) return;
    u8 bit = (u8)(1u << (bus & 7));
    if (bus_seen[bus >> 3] & bit) return;       // 拓扑有环也不重复访问
    bus_seen[bus >> 3] |= bit;

    for (int dev = 0; dev < 32; dev++) pci_probe_device(bus, dev, depth);
}

void PCI_space::pci_probe_device(int bus, int dev, int depth){
    unsigned id;
    if (!pci_read_id(bus, dev, 0, id)) return;

    pci_read_config(bus, dev, 0, id);
    u8 header_type = config.back().Header_type;
    pci_follow_bridge(config.back(), depth);

    if (!(header_type & 0x80)) return;          // 单 function 设备

    // 多 function 设备的空 function 是常态（PCH 的 0:1f.1 就常是空的），
    // 跳过它而不是收摊，否则后面的 SATA/SMBus 会被整段丢掉。
    for (int func = 1; func < 8; func++) {
        if (!pci_read_id(bus, dev, func, id)) continue;
        pci_read_config(bus, dev, func, id);
        pci_follow_bridge(config.back(), depth);
    }
}

PCI_space::PCI_addr *PCI_space::find_addr(void *cfg) {
    size_t i = 0;
    for (auto &c : config) {
        if (static_cast<void *>(&c) == cfg)
            return i < addr_l.get_size() ? &addr_l[i] : nullptr;
        ++i;
    }
    return nullptr;
}

void PCI_space::set_mod(void *cfg) {
    auto addr = find_addr(cfg);
    if (!addr) {
        kout << "[PCI] set_mod: unknown device\n";
        return;
    }

    constexpr int command_reg = 0x04;
    constexpr unsigned need =
        static_cast<unsigned>(Commmand_bits::command_memory_space) |
        static_cast<unsigned>(Commmand_bits::command_bus_master);

    unsigned cmd = pci_read(addr->bus, addr->dev, addr->func, command_reg);
    if ((cmd & need) != need) {
        pci_write(addr->bus, addr->dev, addr->func, command_reg, cmd | need);
        cmd = pci_read(addr->bus, addr->dev, addr->func, command_reg);
    }

    // Intel ICH7 SATA：PCS(0x92) 的 bit0-3 是端口时钟使能。
    // BIOS 可能只给启动端口开时钟，甚至全关；端口时钟没开时
    // PxSSTS 永远读 0，COMRESET 也不会建立链路。
    // PCI 配置里的 0x90 是 dword：MAP(0x90)、PCS(0x92)、IR(0x94)。
    auto *pc = static_cast<PCI_device_config *>(cfg);
    if (pc && pc->vender_ID == 0x8086 && (pc->Device_ID & 0xFFF8u) == 0x27C0u) {
        unsigned d = pci_read(addr->bus, addr->dev, addr->func, 0x90);
        unsigned pcs = (d >> 16) & 0xFFu;
        if ((pcs & 0x0Fu) != 0x0Fu) {
            pci_write(addr->bus, addr->dev, addr->func, 0x90, d | (0x0Fu << 16));
            d = pci_read(addr->bus, addr->dev, addr->func, 0x90);
        }
        kout << "[PCI] PCS "; kout.hex((u8)pcs);
        kout << "->"; kout.hex((u8)((d >> 16) & 0xFFu)); kout << '\n';
    }

    LocalDebugInfo(
        kout << "[PCI] mod " << (u32)addr->bus << ':' << (u32)addr->dev
             << '.' << (u32)addr->func << " cmd=";
        kout.hex((u16)cmd);
        kout << '\n';
    )
}
