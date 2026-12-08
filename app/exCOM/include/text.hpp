#ifndef __app_include_text_hpp
#define __app_include_text_hpp

#include "screen.hpp"

namespace redos {

/**
 * 把 screen 当 8x16 字符终端用。直接写 screen 的像素缓冲，
 * 不经过内核 GraphicsConsole 的滚屏路径。
 */
class text {
public:
    static constexpr unsigned cell_width = 8;
    static constexpr unsigned cell_height = 16;

    explicit text(screen &scr, unsigned fg = white, unsigned bg = black);

    unsigned columns() const { return scr.width() / cell_width; }
    unsigned rows() const { return scr.height() / cell_height; }

    void clear(unsigned bg = black);
    void at(unsigned row, unsigned col);
    void set_colors(unsigned fg, unsigned bg);
    /** Draw one cell without moving the cursor or wrapping at the edge. */
    void poke(unsigned row, unsigned col, char c);
    void put(char c);

    /** 供 out::set_text 使用：一次接收一行/一段缓冲。 */
    void write(const char *s, unsigned n);

    void flush();

private:
    screen &scr;
    unsigned fg_ = white;
    unsigned bg_ = black;
    unsigned cx_ = 0;
    unsigned cy_ = 0;

    unsigned dirty_x0_ = 0;
    unsigned dirty_y0_ = 0;
    unsigned dirty_x1_ = 0;
    unsigned dirty_y1_ = 0;
    bool dirty_ = false;

    void draw_cell(unsigned x, unsigned y, char c);
    void scroll();
    void mark(unsigned x0, unsigned y0, unsigned x1, unsigned y1);
};

}

#endif
