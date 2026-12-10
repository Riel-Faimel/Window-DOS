#include "text.hpp"
#include "font_ascii.hpp"

namespace redos {

namespace {

constexpr unsigned rect_max = 8;

struct rect {
    unsigned x0, y0, x1, y1;
};

} // namespace

text::text(screen &scr_, unsigned fg, unsigned bg):
    scr{scr_}, fg_{fg & 0x0Fu}, bg_{bg & 0x0Fu} {
    clear(bg_);
}

void text::sync() {
    const unsigned rows = scr.height() / cell_height;
    const unsigned columns = scr.width() / cell_width;
    if (rows == rows_ && columns == columns_) return;

    rows_ = rows > max_rows ? max_rows : rows;
    columns_ = columns > max_columns ? max_columns : columns;

    const cell blank{' ', fg_, bg_};
    for (unsigned y = 0; y < max_rows; ++y)
        for (unsigned x = 0; x < max_columns; ++x) {
            want_[y][x] = blank;
            have_[y][x] = blank;
        }

    have_valid_ = false;
    cx_ = 0;
    cy_ = 0;
}

void text::clear(unsigned bg) {
    bg_ = bg & 0x0Fu;
    sync();

    cx_ = 0;
    cy_ = 0;
    if (!scr.pixels() || !rows_ || !columns_) return;

    const cell blank{' ', fg_, bg_};
    for (unsigned y = 0; y < rows_; ++y)
        for (unsigned x = 0; x < columns_; ++x)
            want_[y][x] = blank;
}

void text::at(unsigned row, unsigned col) {
    if (!rows() || !columns()) return;

    if (row >= rows()) row = rows() - 1;
    if (col >= columns()) col = columns() - 1;
    cx_ = col;
    cy_ = row;
}

void text::set_colors(unsigned fg, unsigned bg) {
    fg_ = fg & 0x0Fu;
    bg_ = bg & 0x0Fu;
}

void text::poke(unsigned row, unsigned col, char c) {
    sync();
    if (!scr.pixels() || row >= rows_ || col >= columns_) return;

    want_[row][col] = cell{c, fg_, bg_};
}

void text::render_cell(unsigned x, unsigned y, const cell &c) {
    auto *pixels = scr.pixels();
    if (!pixels) return;

    unsigned ch = static_cast<unsigned char>(c.ch);
    if (ch < 0x20 || ch > 0x7E) ch = ' ';

    const unsigned char fg = static_cast<unsigned char>((c.attr >> 4) & 0x0Fu);
    const unsigned char bg = static_cast<unsigned char>(c.attr & 0x0Fu);

    const unsigned char *glyph = font_ascii::glyphs[ch - 0x20];
    const unsigned px = x * cell_width;
    const unsigned py = y * cell_height;
    const unsigned pitch = scr.width();

    for (unsigned row = 0; row < cell_height; ++row) {
        const unsigned char bits = glyph[row];
        unsigned char *line = pixels + (py + row) * pitch + px;
        for (unsigned bit = 0; bit < cell_width; ++bit)
            line[bit] = (bits & (0x80u >> bit)) ? fg : bg;
    }
}

void text::scroll() {
    if (!rows_ || !columns_) return;

    for (unsigned y = 1; y < rows_; ++y)
        for (unsigned x = 0; x < columns_; ++x)
            want_[y - 1][x] = want_[y][x];

    const cell blank{' ', fg_, bg_};
    for (unsigned x = 0; x < columns_; ++x) want_[rows_ - 1][x] = blank;

    cy_ = rows_ - 1;
    cx_ = 0;
}

void text::put(char c) {
    sync();
    if (!scr.pixels() || !columns_ || !rows_) return;

    if (c == '\n') {
        cx_ = 0;
        ++cy_;
        if (cy_ >= rows_) scroll();
        return;
    }
    if (c == '\r') { cx_ = 0; return; }
    if (c == '\b') {
        if (cx_) {
            --cx_;
            want_[cy_][cx_] = cell{' ', fg_, bg_};
        }
        return;
    }
    if (c == '\f') {
        clear(bg_);
        return;
    }

    want_[cy_][cx_] = cell{c, fg_, bg_};

    ++cx_;
    if (cx_ >= columns_) {
        cx_ = 0;
        ++cy_;
        if (cy_ >= rows_) scroll();
    }
}

void text::write(const char *s, unsigned n) {
    if (!s) return;

    for (unsigned i = 0; i < n; ++i) put(s[i]);
    flush();
}

void text::flush() {
    sync();
    if (!scr.pixels() || !rows_ || !columns_) return;

    // screen 重新 open 后像素缓冲可能换了地址；此时 have_ 不再代表屏幕内容。
    if (scr.pixels() != last_pixels_) {
        last_pixels_ = scr.pixels();
        have_valid_ = false;
    }

    if (!have_valid_) {
        for (unsigned y = 0; y < rows_; ++y)
            for (unsigned x = 0; x < columns_; ++x) {
                render_cell(x, y, want_[y][x]);
                have_[y][x] = want_[y][x];
            }

        have_valid_ = true;
        scr.flush(0, 0, scr.width(), scr.height());
        return;
    }

    rect rects[rect_max];
    unsigned n = 0;

    bool overflow = false;
    rect all{0, 0, 0, 0};

    for (unsigned y = 0; y < rows_; ++y) {
        unsigned c0 = 0;
        unsigned c1 = 0;
        bool changed = false;

        for (unsigned x = 0; x < columns_; ++x) {
            if (want_[y][x] == have_[y][x]) continue;
            if (!changed) { c0 = x; changed = true; }
            c1 = x + 1;
        }
        if (!changed) continue;

        for (unsigned x = c0; x < c1; ++x) {
            render_cell(x, y, want_[y][x]);
            have_[y][x] = want_[y][x];
        }

        const unsigned x0 = c0 * cell_width;
        const unsigned x1 = c1 * cell_width;
        const unsigned y0 = y * cell_height;
        const unsigned y1 = y0 + cell_height;

        if (!overflow && n && rects[n - 1].y1 == y0 &&
            x0 <= rects[n - 1].x1 && x1 >= rects[n - 1].x0) {
            if (x0 < rects[n - 1].x0) rects[n - 1].x0 = x0;
            if (x1 > rects[n - 1].x1) rects[n - 1].x1 = x1;
            rects[n - 1].y1 = y1;
            continue;
        }

        if (!overflow && n < rect_max) {
            rects[n++] = rect{x0, y0, x1, y1};
            continue;
        }

        // 超过 rect_max：剩余变化并进一个包围盒，保证不丢更新。
        if (!overflow) {
            overflow = true;
            all = rect{x0, y0, x1, y1};
        } else {
            if (x0 < all.x0) all.x0 = x0;
            if (y0 < all.y0) all.y0 = y0;
            if (x1 > all.x1) all.x1 = x1;
            if (y1 > all.y1) all.y1 = y1;
        }
    }

    for (unsigned i = 0; i < n; ++i)
        scr.flush(rects[i].x0, rects[i].y0,
                  rects[i].x1 - rects[i].x0,
                  rects[i].y1 - rects[i].y0);

    if (overflow)
        scr.flush(all.x0, all.y0, all.x1 - all.x0, all.y1 - all.y0);
}

}
