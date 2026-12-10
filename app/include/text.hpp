#ifndef __app_include_text_hpp
#define __app_include_text_hpp

#include "screen.hpp"

namespace redos {

/**
 * 8x16 character terminal on top of a screen pixel buffer.  Drawing is
 * buffered in want_/have_ cells and pushed to the screen by flush().
 */
class text {
public:
    static constexpr unsigned cell_width = 8;
    static constexpr unsigned cell_height = 16;
    static constexpr unsigned max_rows = 64;
    static constexpr unsigned max_columns = 80;

    struct cell {
        char ch = ' ';
        unsigned char attr = 0;

        cell() = default;
        cell(char c, unsigned fg, unsigned bg)
        : ch{c}, attr{static_cast<unsigned char>(((fg & 0x0Fu) << 4) | (bg & 0x0Fu))} {}

        bool operator == (const cell &other) const {
            return ch == other.ch && attr == other.attr;
        }
    };

    explicit text(screen &scr, unsigned fg = white, unsigned bg = black);
    ~text() = default;

    unsigned columns() const { return columns_; }
    unsigned rows() const { return rows_; }

    void clear(unsigned bg = black);
    void at(unsigned row, unsigned col);
    void set_colors(unsigned fg, unsigned bg);
    void poke(unsigned row, unsigned col, char c);
    void put(char c);
    void write(const char *s, unsigned n);
    void flush();

private:
    screen &scr;
    unsigned fg_ = white;
    unsigned bg_ = black;
    unsigned cx_ = 0;
    unsigned cy_ = 0;
    unsigned rows_ = 0;
    unsigned columns_ = 0;

    cell want_[max_rows][max_columns]{};
    cell have_[max_rows][max_columns]{};
    const unsigned char *last_pixels_ = nullptr;
    bool have_valid_ = false;

    void sync();
    void render_cell(unsigned x, unsigned y, const cell &c);
    void scroll();
};

}

#endif
