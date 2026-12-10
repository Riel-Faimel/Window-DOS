#include "appframe.hpp"

namespace redos {

namespace {

unsigned text_len(const char* s) {
    unsigned n = 0;
    while (s && s[n]) ++n;
    return n;
}

void copy_text(char* out, unsigned cap, const char* in) {
    unsigned n = 0;
    for (; in && in[n] && n + 1 < cap; ++n) out[n] = in[n];
    out[n] = '\0';
}

}

frame::~frame() {
    close();
}

bool frame::open() {
    close();

    if (!con_.open()) return false;
    if (!kbd_.open("kbd")) {
        con_.close();
        return false;
    }

    for (unsigned y = 0; y < 64; ++y)
        for (unsigned x = 0; x < 80; ++x) shadow_[y][x] = ' ';

    mx_ = int(columns() / 2);
    my_ = int(rows() / 2);
    buttons_ = 0;
    last_buttons_ = 0;
    return true;
}

void frame::close() {
    mouse(false);
    kbd_.close();
    con_.close();
}

bool frame::valid() const {
    return con_.valid();
}

unsigned frame::rows() const { return con_.rows(); }
unsigned frame::columns() const { return con_.columns(); }

rect frame::body() const {
    const unsigned r = rows();
    return rect{0, 1, columns(), r > 2 ? r - 2 : 0};
}

void frame::side_widths(unsigned left_width, unsigned right_width) {
    const unsigned cols = columns();
    left_w_ = left_width;
    right_w_ = right_width;

    const unsigned max_side = cols > 24 ? (cols - 24) / 2 : 0;
    if (left_w_ > max_side) left_w_ = max_side;
    if (right_w_ > max_side) right_w_ = max_side;

    if (left_w_ + right_w_ + 24 > cols) {
        right_w_ = 0;
        left_w_ = cols > 32 ? (cols - 32) / 2 : 0;
    }
}

rect frame::left() const {
    if (!left_w_) return rect{};
    return rect{0, 1, left_w_, rows() - 2};
}

rect frame::right() const {
    if (!right_w_) return rect{};
    return rect{columns() - right_w_, 1, right_w_, rows() - 2};
}

rect frame::center() const {
    const unsigned x = left_w_ ? left_w_ + 1u : 0u;
    const unsigned right_block = right_w_ ? right_w_ + 1u : 0u;
    const unsigned width = columns() > x + right_block ? columns() - x - right_block : 0;
    return rect{x, 1, width, rows() - 2};
}

void frame::title(const char* left, const char* right) {
    copy_text(title_l_, sizeof title_l_, left);
    copy_text(title_r_, sizeof title_r_, right);
}

void frame::footer(const char* left, const char* right) {
    copy_text(footer_l_, sizeof footer_l_, left);
    copy_text(footer_r_, sizeof footer_r_, right);
}

void frame::shadow_put(unsigned x, unsigned y, char c) {
    if (x < 80 && y < 64) shadow_[y][x] = c ? c : ' ';
}

void frame::draw_separators() {
    if (left_w_) fill(rect{left_w_, 1, 1, rows() - 2}, ' ', black, ui_bar_bg);
    if (right_w_) fill(rect{columns() - right_w_ - 1, 1, 1, rows() - 2}, ' ', black, ui_bar_bg);
}

void frame::chrome() {
    con_.bar(0, title_l_, title_r_);
    con_.bar(rows() - 1, footer_l_, footer_r_);

    for (unsigned x = 0; x < columns() && x < 80; ++x)
        shadow_put(x, 0, ' ');

    fill(body(), ' ', black, white);
    draw_separators();
}

void frame::put(unsigned x, unsigned y, char c, unsigned fg, unsigned bg) {
    if (x >= columns() || y >= rows()) return;
    con_.put(y, x, c, fg, bg);
    shadow_put(x, y, c);
}

void frame::puts(unsigned x, unsigned y, const char* s, unsigned n,
                 unsigned fg, unsigned bg) {
    for (unsigned i = 0; i < n; ++i) put(x + i, y, s[i], fg, bg);
}

void frame::fill(const rect& area, char c, unsigned fg, unsigned bg) {
    for (unsigned row = 0; row < area.h; ++row)
        for (unsigned col = 0; col < area.w; ++col)
            put(area.x + col, area.y + row, c, fg, bg);
}

void frame::clear(const rect& area) {
    fill(area, ' ', ui_fg, ui_bg);
}

void frame::flush() {
    if (mouse_on_ && mx_ >= 0 && my_ >= 0 &&
        mx_ < int(columns()) && my_ < int(rows())) {
        char c = shadow_[my_][mx_];
        con_.put(my_, mx_, c ? c : ' ', ui_bg, ui_fg);
    }
    con_.flush();
}

bool frame::mouse(bool on) {
    if (on == mouse_on_) return mouse_on_;
    if (on) {
        if (!mouse_.open("mouse")) return false;
        mouse_on_ = true;
        mx_ = int(columns() / 2);
        my_ = int(rows() / 2);
        buttons_ = 0;
        last_buttons_ = 0;
    } else {
        mouse_.close();
        mouse_on_ = false;
    }
    return mouse_on_;
}

void frame::mouse_poll() {
    if (!mouse_on_) return;

    unsigned char event[3];
    while (mouse_.read_plain(event, sizeof event) == 3) {
        mx_ += static_cast<signed char>(event[1]);
        my_ += static_cast<signed char>(event[2]);
        buttons_ = event[0];

        if (mx_ < 0) mx_ = 0;
        if (my_ < 0) my_ = 0;
        if (mx_ >= int(columns())) mx_ = int(columns()) - 1;
        if (my_ >= int(rows())) my_ = int(rows()) - 1;
    }
}

bool frame::mouse_click() {
    if (!mouse_on_) return false;
    const bool clicked = (buttons_ & 1) && !(last_buttons_ & 1);
    last_buttons_ = buttons_;
    return clicked;
}

int frame::key() {
    return read_key(kbd_);
}

void frame::wait() {
    con_.wait();
}

void list_view::reset() {
    count_ = 0;
    selected_ = 0;
    top_ = 0;
}

bool list_view::add(const char* text, unsigned attr, unsigned size) {
    if (count_ >= 64) return false;
    copy_text(items_[count_].text, sizeof items_[0].text, text);
    items_[count_].attr = attr;
    items_[count_].size = size;
    ++count_;
    return true;
}

const char* list_view::selected_text() const {
    if (!count_) return "";
    return items_[selected_].text;
}

void list_view::move(int delta) {
    if (!count_) return;

    int next = int(selected_) + delta;
    if (next < 0) next = 0;
    if (next >= int(count_)) next = int(count_) - 1;
    selected_ = static_cast<unsigned>(next);

    const unsigned visible = area_.h ? area_.h : 1;
    if (selected_ < top_) top_ = selected_;
    if (selected_ >= top_ + visible) top_ = selected_ - visible + 1;
}

void list_view::select(unsigned index) {
    if (!count_) return;
    if (index >= count_) index = count_ - 1;
    selected_ = index;

    const unsigned visible = area_.h ? area_.h : 1;
    if (selected_ < top_) top_ = selected_;
    if (selected_ >= top_ + visible) top_ = selected_ - visible + 1;
}

void list_view::draw(frame& ui) const {
    if (!area_.has()) return;

    ui.fill(area_, ' ', ui_fg, ui_bg);
    if (!count_) return;

    const unsigned visible = area_.h;
    for (unsigned row = 0; row < visible && top_ + row < count_; ++row) {
        const item& it = items_[top_ + row];
        const bool active = (top_ + row) == selected_;
        const unsigned fg = active ? ui_bg : ui_fg;
        const unsigned bg = active ? ui_fg : ui_bg;

        unsigned n = text_len(it.text);
        if (n > area_.w - 1) n = area_.w - 1;
        ui.puts(area_.x, area_.y + row, it.text, n, fg, bg);
    }
}

}
