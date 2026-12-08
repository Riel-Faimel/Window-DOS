#ifndef __kernel_drv_screen_vga_hw_hpp
#define __kernel_drv_screen_vga_hw_hpp

#include <global/type.hpp>
#include <port>

namespace vga {

constexpr u16 misc_port  = 0x3C2;
constexpr u16 seq_port   = 0x3C4;
constexpr u16 crtc_port  = 0x3D4;
constexpr u16 gc_port    = 0x3CE;
constexpr u16 ac_port    = 0x3C0;
constexpr u16 ac_status  = 0x3DA;
constexpr u16 dac_write  = 0x3C8;
constexpr u16 dac_data   = 0x3C9;
constexpr u16 pel_mask   = 0x3C6;

constexpr unsigned width     = 640;
constexpr unsigned height    = 480;
constexpr unsigned row_bytes = width / 8;

inline void write_reg(u16 port, u8 index, u8 value) {
    outb(index, port);
    outb(value, port + 1);
}

inline u8 read_crtc(u8 index) {
    outb(index, crtc_port);
    return inb(crtc_port + 1);
}

inline volatile u8 *fb() {
    return reinterpret_cast<volatile u8 *>(0xA0000u);
}

} // namespace vga

#endif
