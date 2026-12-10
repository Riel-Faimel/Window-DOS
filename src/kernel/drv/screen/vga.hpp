#pragma once
#ifndef __kernel_drv_screen_vga_hpp
#define __kernel_drv_screen_vga_hpp

#include <global/type.hpp>
#include <interface/srvdev/screen.hpp>

class VGA_text_mode {
    volatile unsigned short * buffer = (unsigned short *)0x000B8000;
    static constexpr unsigned int size = 0xBFFFF - 0xB8000;
    unsigned line = 0;
    unsigned offset = 0;
public:
    VGA_text_mode();
    ~VGA_text_mode() = default;

    void clear();
    void print(const char *str, char = '\0') volatile;
    void _prt(char);
private:
    void push() volatile;
    void full(unsigned char data, unsigned char attr = 0x00);
    
    void return_carriage() volatile;
    void newline() volatile;
    void back() volatile;
//debug
    void pt(const char *str, unsigned offset = 0);
};

/**
 * mode 12h 的 Screen 后端。
 *
 * 屏幕内容放在一块 640x480 的 Pixel 数组里（1.2MB，运行时分配），
 * 修改按行标脏；flush() 只把脏行打包成 4 个位平面写进显存。
 * 颜色只有低 4 位有效，VGA 侧直接截断成调色板索引。
 */
class VGA_graph_mode final : public Screen {
    class VGA_row final : public Screen::Row {
        VGA_graph_mode *scr;
        unsigned y;
    public:
        explicit VGA_row(VGA_graph_mode *s): scr{s}, y{0} {}
        void select(unsigned y_) { y = y_; }
        Pixel &operator[](unsigned x) override;
    };

    /** 每行的半开脏区间 [lo, hi)；空区间 hi <= lo。 */
    struct Span {
        u16 lo = 640;
        u16 hi = 0;
    };

    Pixel *frame = nullptr;
    Span dirty[480];
    VGA_row row;

public:
    VGA_graph_mode();
    ~VGA_graph_mode();

    Row &operator[](unsigned y) override;
    unsigned width() const override { return 640; }
    unsigned height() const override { return 480; }
    void flush() override;
    void wait() override;

    bool valid() const { return frame != nullptr; }
};

#endif