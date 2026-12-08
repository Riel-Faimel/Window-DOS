#include "text.hpp"
#include "font_ascii.hpp"

namespace redos {

text::text(screen &scr_, unsigned fg, unsigned bg):
    scr{scr_}, fg_{fg & 0x0Fu}, bg_{bg & 0x0Fu} {
    clear(bg_);
}

void text::mark(unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
    if (!scr.pixels()) return;

    if (x0 > x1) { const unsigned t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { const unsigned t = y0; y0 = y1; y1 = t; }
    if (x0 >= scr.width() || y0 >= scr.height()) return;

    if (x1 > scr.width()) x1 = scr.width();
    if (y1 > scr.height()) y1 = scr.height();
    if (x0 >= x1 || y0 >= y1) return;

    if (!dirty_) {
        dirty_x0_ = x0;
        dirty_y0_ = y0;
        dirty_x1_ = x1;
        dirty_y1_ = y1;
        dirty_ = true;
        return;
    }

    if (x0 < dirty_x0_) dirty_x0_ = x0;
    if (y0 < dirty_y0_) dirty_y0_ = y0;
    if (x1 > dirty_x1_) dirty_x1_ = x1;
    if (y1 > dirty_y1_) dirty_y1_ = y1;
}

void text::clear(unsigned bg) {
    bg_ = bg & 0x0Fu;
    cx_ = 0;
    cy_ = 0;

    auto *pixels = scr.pixels();
    if (!pixels) return;

    const unsigned count = scr.width() * scr.height();
    for (unsigned i = 0; i < count; ++i)
        pixels[i] = static_cast<unsigned char>(bg_);

    mark(0, 0, scr.width(), scr.height());
    flush();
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
    if (!scr.pixels() || row >= rows() || col >= columns()) return;

    draw_cell(col, row, c);
    mark(col * cell_width, row * cell_height,
         col * cell_width + cell_width, row * cell_height + cell_height);
}

void text::draw_cell(unsigned x, unsigned y, char c) {
    auto *pixels = scr.pixels();
    if (!pixels) return;

    unsigned ch = static_cast<unsigned char>(c);
    if (ch < 0x20 || ch > 0x7E) ch = ' ';

    const unsigned char *glyph = font_ascii::glyphs[ch - 0x20];
    const unsigned px = x * cell_width;
    const unsigned py = y * cell_height;
    const unsigned pitch = scr.width();

    for (unsigned row = 0; row < cell_height; ++row) {
        const unsigned char bits = glyph[row];
        unsigned char *line = pixels + (py + row) * pitch + px;
        for (unsigned bit = 0; bit < cell_width; ++bit)
            line[bit] = (bits & (0x80u >> bit))
                ? static_cast<unsigned char>(fg_)
                : static_cast<unsigned char>(bg_);
    }
}

void text::scroll() {
    auto *pixels = scr.pixels();
    if (!pixels) return;

    const unsigned width = scr.width();
    const unsigned height = scr.height();
    if (height < cell_height) return;

    for (unsigned y = 0; y + cell_height < height; ++y)
        for (unsigned x = 0; x < width; ++x)
            pixels[y * width + x] = pixels[(y + cell_height) * width + x];

    for (unsigned y = height - cell_height; y < height; ++y)
        for (unsigned x = 0; x < width; ++x)
            pixels[y * width + x] = static_cast<unsigned char>(bg_);

    cy_ = rows() - 1;
    mark(0, 0, width, height);
}

void text::put(char c) {
    if (!scr.pixels() || !columns() || !rows()) return;

    if (c == '\n') {
        cx_ = 0;
        ++cy_;
        if (cy_ >= rows()) scroll();
        return;
    }
    if (c == '\r') { cx_ = 0; return; }
    if (c == '\b') {
        if (cx_) {
            --cx_;
            draw_cell(cx_, cy_, ' ');
            mark(cx_ * cell_width, cy_ * cell_height,
                 cx_ * cell_width + cell_width, cy_ * cell_height + cell_height);
        }
        return;
    }
    if (c == '\f') {
        clear(bg_);
        return;
    }

    draw_cell(cx_, cy_, c);
    mark(cx_ * cell_width, cy_ * cell_height,
         cx_ * cell_width + cell_width, cy_ * cell_height + cell_height);

    ++cx_;
    if (cx_ >= columns()) {
        cx_ = 0;
        ++cy_;
        if (cy_ >= rows()) scroll();
    }
}

void text::write(const char *s, unsigned n) {
    if (!s) return;

    for (unsigned i = 0; i < n; ++i) put(s[i]);
    flush();
}

void text::flush() {
    if (!dirty_) return;

    scr.flush(dirty_x0_, dirty_y0_,
              dirty_x1_ - dirty_x0_, dirty_y1_ - dirty_y0_);
    dirty_ = false;
}

}
