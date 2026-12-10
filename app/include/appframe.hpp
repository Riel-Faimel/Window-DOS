#ifndef __app_include_appframe_hpp
#define __app_include_appframe_hpp

#include "console.hpp"
#include "pipe.hpp"
#include "screen.hpp"

namespace redos {

struct rect {
    unsigned x = 0;
    unsigned y = 0;
    unsigned w = 0;
    unsigned h = 0;

    bool has() const { return w && h; }
};

/**
 * Full-screen character application frame: title row, body, status row.
 * mouse/keyboard are optional and opened by open()/mouse(true).
 */
class frame {
public:
    frame() = default;
    ~frame();

    bool open();
    void close();
    bool valid() const;

    unsigned rows() const;
    unsigned columns() const;

    rect body() const;
    rect left() const;
    rect right() const;
    rect center() const;
    void side_widths(unsigned left_width, unsigned right_width);

    void title(const char *left, const char *right = nullptr);
    void footer(const char *left, const char *right = nullptr);
    void chrome();

    void put(unsigned x, unsigned y, char c,
             unsigned fg = ui_fg, unsigned bg = ui_bg);
    void puts(unsigned x, unsigned y, const char *s, unsigned n,
              unsigned fg = ui_fg, unsigned bg = ui_bg);
    void fill(const rect &area, char c,
              unsigned fg = ui_fg, unsigned bg = ui_bg);
    void clear(const rect &area);
    void flush();

    bool mouse(bool on);
    void mouse_poll();
    bool mouse_click();

    int key();
    void wait();

private:
    console con_;
    pipe kbd_;
    pipe mouse_;
    char shadow_[64][80] = {};
    char title_l_[96] = {};
    char title_r_[96] = {};
    char footer_l_[96] = {};
    char footer_r_[96] = {};
    unsigned left_w_ = 0;
    unsigned right_w_ = 0;
    int mx_ = 0;
    int my_ = 0;
    unsigned buttons_ = 0;
    unsigned last_buttons_ = 0;
    bool mouse_on_ = false;

    void shadow_put(unsigned x, unsigned y, char c);
    void draw_separators();
};

class list_view {
public:
    struct item {
        char text[64] = {};
        unsigned attr = 0;
        unsigned size = 0;
    };

    list_view() = default;

    void reset();
    bool add(const char *text, unsigned attr, unsigned size);
    const char *selected_text() const;
    void move(int delta);
    void select(unsigned index);
    void set_rect(const rect &area) { area_ = area; }
    void draw(frame &ui) const;

    unsigned count() const { return count_; }
    unsigned selected() const { return selected_; }

private:
    rect area_{};
    item items_[64]{};
    unsigned count_ = 0;
    unsigned selected_ = 0;
    unsigned top_ = 0;
};

}

#endif
