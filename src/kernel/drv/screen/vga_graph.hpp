#ifndef __kernel_drv_screen_vga_graph_hpp
#define __kernel_drv_screen_vga_graph_hpp

#include <global/pds.hpp>
#include <interface/hardev/device.hpp>

struct PCI_device_config;

/**
 * VGA 兼容显示控制器的图形模式驱动。
 *
 * 只改显存/时序模式（Sequencer、Graphics Controller、Attribute Controller、
 * DAC），完全不碰 CRTC：沿用固件已经设好的文本模式行/场时序，把字符单元
 * 从 9 dot 切成 8 dot，于是同一套 CRTC 计数变成 640x400 像素。
 */

namespace {
    
class VGA_graph final : public DeviceDriver {
    PCI_device_config *cfg = nullptr;
public:
    explicit VGA_graph(pds::DeviceInfo *info);
    void work() override;
    void off() override;
};

} // namespace 

#endif
