#ifndef __app_include_console_hpp
#define __app_include_console_hpp

#include "pipe.hpp"
#include "screen.hpp"
#include "text.hpp"

namespace redos {

/** Default UI colours: black ink on white paper. */
constexpr unsigned ui_fg = black;
constexpr unsigned ui_bg = white;
constexpr unsigned ui_bar_bg = light_gray;

/** Keys returned by read_key() on top of ordinary bytes. */
enum key_code : int {
    key_unknown = 0,
    key_escape = 0x1B,
    key_backspace = 0x08,
    key_tab = 0x09,
    key_enter = 0x0A,
    key_up = 0x100,
    key_down,
    key_left,
    key_right,
    key_home,
    key_end,
    key_page_up,
    key_page_down,
    key_delete,
    key_insert,
};

/** Blocking key read.  Ordinary bytes come back as-is; special keys as
 *  key_code values.  ESC alone returns key_escape; ESC [ x sequences are
 *  decoded for arrows, home/end, delete and page keys. */
int read_key(pipe &kbd);

/** Small helpers for building status lines without a printf. */
unsigned append(char *dst, unsigned cap, unsigned used, const char *s);
unsigned append_uint(char *dst, unsigned cap, unsigned used, unsigned value);
unsigned append_hex(char *dst, unsigned cap, unsigned used, unsigned value,
                    unsigned digits);

/**
 * Full-screen character UI: row 0 title, rows 1..rows-2 body, last row
 * status.  Built directly on screen + text; all drawing is buffered and
 * pushed by flush().
 */
class console {
public:
    console() = default;
    ~console();

    bool open(const char *name = "screen");
    void close();
    bool valid() const { return scr_.valid(); }

    unsigned columns() const { return scr_.width() / text::cell_width; }
    unsigned rows() const { return scr_.height() / text::cell_height; }
    unsigned body_rows() const { return rows() > 2 ? rows() - 2 : 0; }
    static constexpr unsigned body_top = 1;

    void clear(unsigned fg = ui_fg, unsigned bg = ui_bg);

    void fill(unsigned row, unsigned col, unsigned n, char ch,
              unsigned fg, unsigned bg);
    void put(unsigned row, unsigned col, char ch, unsigned fg, unsigned bg);
    void puts(unsigned row, unsigned col, const char *s, unsigned n,
              unsigned fg, unsigned bg);

    /** Inverted single-line bar: left text, optional right-aligned text. */
    void bar(unsigned row, const char *left, const char *right = nullptr);

    void flush();
    void wait();

    screen &scr() { return scr_; }
    text &cells() { return txt_; }

private:
    screen scr_;
    text txt_{scr_};
};

}

#endif
