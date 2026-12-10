#include "console.hpp"

namespace redos {

namespace {

unsigned length(const char *s) {
    unsigned n = 0;
    while (s && s[n]) ++n;
    return n;
}

}

console::~console() {
    close();
}

bool console::open(const char *name) {
    close();
    if (!scr_.open(name)) return false;
    clear();
    return true;
}

void console::close() {
    scr_.close();
}

void console::clear(unsigned fg, unsigned bg) {
    if (!valid()) return;

    txt_.set_colors(fg, bg);
    txt_.clear(bg);
}

void console::fill(unsigned row, unsigned col, unsigned n, char ch,
                   unsigned fg, unsigned bg) {
    if (!valid() || row >= rows()) return;

    const unsigned width = columns();
    if (col >= width) return;
    if (n > width - col) n = width - col;

    txt_.set_colors(fg, bg);
    for (unsigned i = 0; i < n; ++i) txt_.poke(row, col + i, ch);
}

void console::put(unsigned row, unsigned col, char ch,
                  unsigned fg, unsigned bg) {
    if (!valid() || row >= rows() || col >= columns()) return;

    txt_.set_colors(fg, bg);
    txt_.poke(row, col, ch);
}

void console::puts(unsigned row, unsigned col, const char *s, unsigned n,
                   unsigned fg, unsigned bg) {
    if (!valid() || !s || row >= rows()) return;

    const unsigned width = columns();
    if (col >= width) return;
    if (n > width - col) n = width - col;

    txt_.set_colors(fg, bg);
    for (unsigned i = 0; i < n; ++i) txt_.poke(row, col + i, s[i]);
}

void console::bar(unsigned row, const char *left, const char *right) {
    if (!valid() || row >= rows()) return;

    constexpr unsigned fg = black;
    constexpr unsigned bg = ui_bar_bg;
    const unsigned width = columns();

    fill(row, 0, width, ' ', fg, bg);

    if (left) puts(row, 0, left, length(left), fg, bg);

    if (right) {
        const unsigned n = length(right);
        if (n < width) puts(row, width - n, right, n, fg, bg);
    }
}

void console::flush() {
    if (valid()) txt_.flush();
}

void console::wait() {
    if (valid()) scr_.wait();
}

int read_key(pipe &kbd) {
    char c = 0;
    if (kbd.read(&c, 1) != 1) return key_unknown;

    const unsigned char byte = static_cast<unsigned char>(c);
    if (byte != 0x1B) {
        if (byte == 0x7F) return key_backspace;
        if (byte == '\r') return key_enter;
        return byte;
    }

    char bracket = 0;
    if (kbd.read(&bracket, 1) != 1 || bracket != '[') return key_escape;

    char code = 0;
    if (kbd.read(&code, 1) != 1) return key_escape;

    switch (code) {
    case 'A': return key_up;
    case 'B': return key_down;
    case 'C': return key_right;
    case 'D': return key_left;
    case 'H': return key_home;
    case 'F': return key_end;
    default: break;
    }

    if (code >= '1' && code <= '8') {
        char tilde = 0;
        if (kbd.read(&tilde, 1) != 1) return key_escape;
        switch (code) {
        case '1': case '7': return key_home;
        case '2': return key_insert;
        case '3': return key_delete;
        case '4': case '8': return key_end;
        case '5': return key_page_up;
        case '6': return key_page_down;
        default: break;
        }
    }

    return key_unknown;
}

unsigned append(char *dst, unsigned cap, unsigned used, const char *s) {
    if (!dst) return used;

    while (s && *s && used + 1 < cap) dst[used++] = *s++;
    dst[used] = '\0';
    return used;
}

unsigned append_uint(char *dst, unsigned cap, unsigned used, unsigned value) {
    char tmp[16];
    unsigned n = 0;

    if (!value) tmp[n++] = '0';
    while (value) {
        tmp[n++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (n && used + 1 < cap) dst[used++] = tmp[--n];
    dst[used] = '\0';
    return used;
}

unsigned append_hex(char *dst, unsigned cap, unsigned used, unsigned value,
                    unsigned digits) {
    static const char table[] = "0123456789ABCDEF";
    char tmp[16];
    unsigned n = 0;

    while (value && n < 8) {
        tmp[n++] = table[value & 0x0F];
        value >>= 4;
    }
    while (n < digits && n < 16) tmp[n++] = '0';

    while (n && used + 1 < cap) dst[used++] = tmp[--n];
    dst[used] = '\0';
    return used;
}

}
