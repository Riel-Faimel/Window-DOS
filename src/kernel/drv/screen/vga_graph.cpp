#pragma GCC optimize("Os")
#include "vga_graph.hpp"
#include "vga.hpp"
#include "vga_hw.hpp"
#include "console.hpp"
#include "screen_srv.hpp"
#include <SrvDevMgr/SM.hpp>
#include <global/macro.hpp>
#include <interface/hardev/drvhead.hpp>
#include <port>
#include <stdio>
#include <drv/bus/PCI/pci.hpp>

InsideModuleRecord PDevDrv head {
    ProgIFIndex::PCI_Display,
    pds::DeviceInfo::ClassType::graph,
    [](pds::DeviceInfo *info) -> DeviceDriver *{ return new VGA_graph{info}; }
};

namespace {

// 标准 16 色 EGA 调色板（6 bit 分量）。
constexpr u8 ega_palette[16 * 3] = {
    0x00, 0x00, 0x00,  0x00, 0x00, 0x2A,  0x00, 0x2A, 0x00,  0x00, 0x2A, 0x2A,
    0x2A, 0x00, 0x00,  0x2A, 0x00, 0x2A,  0x2A, 0x15, 0x00,  0x2A, 0x2A, 0x2A,
    0x15, 0x15, 0x15,  0x15, 0x15, 0x3F,  0x15, 0x3F, 0x15,  0x15, 0x3F, 0x3F,
    0x3F, 0x15, 0x15,  0x3F, 0x15, 0x3F,  0x3F, 0x3F, 0x15,  0x3F, 0x3F, 0x3F,
};

// IBM VGA BIOS 的 mode 12h：640x480、16 色、4 位平面、25.175MHz、800x525。
// CR00..CR17（CR11 的 bit7 = 0，顺便解锁）。
constexpr u8 crtc_mode12[24] = {
    0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0x0B, 0x3E,
    0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xEA, 0x8C, 0xDF, 0x28, 0x00, 0xE7, 0x04, 0xE3,
};

// VGA 字符发生器（plane 2）里固件装好的 8x16 字模，256 字符 x 32 字节。
u8 font_store[8192];

GraphicsConsole *graphics_console = nullptr;

void restore_console() {
    if (graphics_console) graphics_console->repaint();
}

void set_mode12h() {
    outb(0xE3, vga::misc_port);             // 25.175MHz, color, RAM enable, neg sync

    vga::write_reg(vga::seq_port, 0x00, 0x01);  // 复位 sequencer

    // CRTC：先解锁 CR11 bit7，避免 CR00..CR07 被写保护。
    outb(0x11, vga::crtc_port);
    const u8 cr11 = inb(vga::crtc_port + 1);
    outb(0x11, vga::crtc_port);
    outb(cr11 & 0x7F, vga::crtc_port + 1);
    for (u8 i = 0; i < 24; ++i)
        vga::write_reg(vga::crtc_port, i, crtc_mode12[i]);

    // Sequencer：8 dot/字符、4 平面、odd/even 关、chain4 关。
    vga::write_reg(vga::seq_port, 0x01, 0x01);
    vga::write_reg(vga::seq_port, 0x02, 0x0F);
    vga::write_reg(vga::seq_port, 0x03, 0x00);
    vga::write_reg(vga::seq_port, 0x04, 0x06);

    // Graphics Controller：写模式 0，A0000 64KB，图形模式。
    vga::write_reg(vga::gc_port, 0x00, 0x00);
    vga::write_reg(vga::gc_port, 0x01, 0x00);
    vga::write_reg(vga::gc_port, 0x02, 0x00);
    vga::write_reg(vga::gc_port, 0x03, 0x00);
    vga::write_reg(vga::gc_port, 0x04, 0x00);
    vga::write_reg(vga::gc_port, 0x05, 0x00);
    vga::write_reg(vga::gc_port, 0x06, 0x05);
    vga::write_reg(vga::gc_port, 0x07, 0x0F);
    vga::write_reg(vga::gc_port, 0x08, 0xFF);

    // Attribute Controller：16 色调色板 + 图形模式（无 blink / 非 8-bit color）。
    (void)inb(vga::ac_status);
    for (u8 i = 0; i < 16; ++i) {
        outb(i, vga::ac_port);
        outb(i, vga::ac_port);
    }
    outb(0x10, vga::ac_port); outb(0x01, vga::ac_port);   // mode: graphics, 16 colors
    outb(0x11, vga::ac_port); outb(0x00, vga::ac_port);   // overscan
    outb(0x12, vga::ac_port); outb(0x0F, vga::ac_port);   // color plane enable
    outb(0x13, vga::ac_port); outb(0x00, vga::ac_port);   // horizontal panning
    outb(0x14, vga::ac_port); outb(0x00, vga::ac_port);   // color select
    outb(0x20, vga::ac_port);                             // enable palette

    // DAC
    outb(0xFF, vga::pel_mask);
    outb(0x00, vga::dac_write);
    for (unsigned i = 0; i < 16 * 3; ++i) outb(ega_palette[i], vga::dac_data);

    vga::write_reg(vga::seq_port, 0x00, 0x03);  // 释放复位
}

/**
 * 从 plane 2 复制字符发生器字模。必须在清屏前做：
 * 清屏会覆盖 plane 2 的前 38400 字节，字模就在那里。
 */
void read_font() {
    vga::write_reg(vga::gc_port, 0x05, 0x00);   // read mode 0 / write mode 0
    vga::write_reg(vga::gc_port, 0x04, 0x02);   // read plane 2
    for (unsigned i = 0; i < sizeof(font_store); ++i)
        font_store[i] = vga::fb()[i];
    vga::write_reg(vga::gc_port, 0x04, 0x00);
}

void clear_screen() {
    vga::write_reg(vga::gc_port, 0x00, 0x00);
    vga::write_reg(vga::gc_port, 0x01, 0x00);
    vga::write_reg(vga::gc_port, 0x03, 0x00);
    vga::write_reg(vga::gc_port, 0x05, 0x00);
    vga::write_reg(vga::gc_port, 0x08, 0xFF);
    vga::write_reg(vga::seq_port, 0x02, 0x0F);

    for (unsigned i = 0; i < vga::row_bytes * vga::height; ++i)
        vga::fb()[i] = 0x00;
}

} // namespace

VGA_graph::VGA_graph(pds::DeviceInfo *info):
    cfg{static_cast<PCI_device_config *>(info ? info->config : nullptr)} {}

void VGA_graph::work() {
    const u16 vendor = cfg ? cfg->vender_ID : 0;
    const u16 device = cfg ? cfg->Device_ID : 0;

    set_mode12h();
    read_font();
    clear_screen();

    auto *screen = new VGA_graph_mode;
    if (!screen || !screen->valid()) {
        kout << "[VGA] " << vendor << ':' << device << " no shadow memory\n";
        delete screen;
        return;
    }

    auto *console = new GraphicsConsole(*screen, font_store);
    graphics_console = console;
    vgatextout.set_graphics(console);
    screenmanager.regist(screen, "screen", restore_console);

    kout << "[VGA] " << vendor << ':' << device << " graphics 640x480x16\n";
    LocalDebugInfo(
        kout << "\n";
        kout << "UPPER  ABCDEFGHIJKLMNOPQRSTUVWXYZ\n";
        kout << "lower  abcdefghijklmnopqrstuvwxyz\n";
        kout << "MIXED  AaBbCcDdEeFfGgHhIiJjKkLlMmNnOoPpQqRrSsTtUuVvWwXxYyZz\n";
        kout << "DIGIT  0123456789\n";
        kout << "PUNCT  !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~\n";
    )
}

void VGA_graph::off() {
    // 驱动没有向 kom 注册任何对象；图形模式是一次性的硬件状态，
    // 这里不恢复文本模式（恢复需要重写 CRTC，超出本驱动范围）。
}
