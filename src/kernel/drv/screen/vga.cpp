#include "vga.hpp"
#include "vga_hw.hpp"
#include <global/new.hpp>
#include <bytes>

// 注意：属性字节 bit7 是 blink 位。0xF0 会把 bit7 置 1，真机 VGA（默认使能
// 属性控制器的 blink）会让所有字符以约 1.9Hz 明灭，看起来像屏幕在反复清屏；
// 模拟器通常不实现 blink，所以在 QEMU 里看不出来。
// 0x70 = 前景黑(0) + 背景浅灰(7)，blink=0。
#define DisplayAttribute 0x70
#define NewlineWithCarriage true
#define BackWithSpace true


#define LINE_SIZE 80
#define LINE_NUM 25

__attribute__((optimize("O0")))
VGA_text_mode::VGA_text_mode(){ clear(); }

void VGA_text_mode::_prt(char ch){
    switch(ch){
    case '\r':
        return_carriage();
        break;
    case '\n':
        newline();  // 换行
        return;
    case '\b':
        back();
        return;
    default:
        buffer[line * LINE_SIZE + offset] = DisplayAttribute << 8 | ch;
        offset++;
        break;
    }
    if(offset >= LINE_SIZE){  // 行满自动换行
        newline();
        return_carriage();
    }
}

__attribute__((optimize("O3")))
void VGA_text_mode::full(unsigned char data, unsigned char attr){
    unsigned char style;
    if(attr)style = attr;
    else style = DisplayAttribute;
    for (unsigned i = 0;i < LINE_SIZE * LINE_NUM;i++){
        buffer[i] = style << 8 | data;
    }
}

void VGA_text_mode::clear(){
    full(' ');
    line = 0;
    offset = 0;
}

void VGA_text_mode::push() volatile{
    unsigned i = 0;
    for(;i < LINE_NUM - 1;i++){
        for(unsigned j = 0;j < LINE_SIZE;j++){
            buffer[LINE_SIZE * i + j] = buffer[LINE_SIZE * (i + 1) + j];
        }
    }
    for(unsigned j = 0;j < LINE_SIZE;j++){
        buffer[LINE_SIZE * i + j] = (DisplayAttribute << 8) | ' ';
    }
}

void VGA_text_mode::print(const char *str, char end) volatile {
    for(unsigned i = 0; str[i] != end; i++){
        switch(str[i]){
        case '\r':
            return_carriage();
            break;
        case '\n':
            newline();  // 换行
            continue;
        case '\b':
            back();
            continue;
        default:
            buffer[line * LINE_SIZE + offset] = DisplayAttribute << 8 | str[i];
            offset+=1;
            break;
        }
        if(offset >= LINE_SIZE){  // 行满自动换行
            newline();
            return_carriage();
        }
    };
}

void VGA_text_mode::return_carriage() volatile {
    offset = 0;
}

void VGA_text_mode::newline() volatile {
    line+=1;
    if(line < LINE_NUM){
        if(NewlineWithCarriage)offset = 0;
        return ;
    }
    push();
    line = LINE_NUM - 1;
    if(NewlineWithCarriage)offset = 0;
}

void VGA_text_mode::back() volatile{
    if (offset > 0) {
        offset-=1;
        if(BackWithSpace)buffer[LINE_SIZE * line + offset] = (DisplayAttribute << 8) | ' ';
    } else if (line > 0) {
        line-=1;
        offset = LINE_SIZE - 1;
        if(BackWithSpace)buffer[LINE_SIZE * line + offset] = (DisplayAttribute << 8) | ' ';
    }
}

void VGA_text_mode::pt(const char *str, unsigned offset){
    for(unsigned i = 0;str[i];i++){
        buffer[offset + i] = 0x1F00 | str[i];
    }
}

VGA_graph_mode::VGA_graph_mode(): row{this} {
    constexpr unsigned total = 640u * 480u;
    frame = new Screen::Pixel[total];
    if (!frame) return;

    for (unsigned i = 0; i < total; ++i) frame[i] = Screen::Pixel{};
    for (unsigned y = 0; y < 480; ++y) dirty[y] = true;
}

VGA_graph_mode::~VGA_graph_mode() {
    delete[] frame;
}

Screen::Row &VGA_graph_mode::operator[](unsigned y) {
    if (y >= 480) y = 479;
    row.select(y);
    return row;
}

Screen::Pixel &VGA_graph_mode::VGA_row::operator[](unsigned x) {
    if (x >= 640) x = 639;
    scr->dirty[y] = true;
    return scr->frame[y * 640u + x];
}

void VGA_graph_mode::flush() {
    if (!frame) return;

    // 平面写：write mode 0、bit mask 全开，按 plane 逐行写。
    vga::write_reg(vga::gc_port, 0x00, 0x00);
    vga::write_reg(vga::gc_port, 0x01, 0x00);
    vga::write_reg(vga::gc_port, 0x03, 0x00);
    vga::write_reg(vga::gc_port, 0x05, 0x00);
    vga::write_reg(vga::gc_port, 0x08, 0xFF);

    u8 planes[4][vga::row_bytes];

    for (unsigned y = 0; y < 480; ++y) {
        if (!dirty[y]) continue;

        for (unsigned p = 0; p < 4; ++p)
            for (unsigned b = 0; b < vga::row_bytes; ++b) planes[p][b] = 0;

        const Screen::Pixel *line = frame + y * 640u;
        for (unsigned b = 0; b < vga::row_bytes; ++b) {
            u8 p0 = 0, p1 = 0, p2 = 0, p3 = 0;
            for (unsigned bit = 0; bit < 8; ++bit) {
                const u32 color =
                    static_cast<u32>(line[b * 8u + bit]) & 0x0Fu;
                const u8 mask = static_cast<u8>(0x80u >> bit);
                if (color & 1u) p0 |= mask;
                if (color & 2u) p1 |= mask;
                if (color & 4u) p2 |= mask;
                if (color & 8u) p3 |= mask;
            }
            planes[0][b] = p0;
            planes[1][b] = p1;
            planes[2][b] = p2;
            planes[3][b] = p3;
        }

        for (unsigned p = 0; p < 4; ++p) {
            vga::write_reg(vga::seq_port, 0x02, static_cast<u8>(1u << p));
            for (unsigned b = 0; b < vga::row_bytes; ++b) {
                vga::fb()[y * vga::row_bytes + b] = planes[p][b];
            }
        }

        dirty[y] = false;
    }
}

void VGA_graph_mode::wait() {
    // bit3 = vertical retrace；先等当前场结束，再等下一场开始。
    // 加自旋上限，避免某些环境里状态位不翻转时把 worker 永久卡住。
    for (unsigned i = 0; i < 1000000u && (inb(vga::ac_status) & 0x08); ++i) {}
    for (unsigned i = 0; i < 1000000u && !(inb(vga::ac_status) & 0x08); ++i) {}
}