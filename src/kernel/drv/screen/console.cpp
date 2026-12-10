#include "console.hpp"
#include "font_ascii.hpp"

// 控制台配色：0-15 是 EGA 调色板索引，改这里即可（和 VGA_text_mode 的
// DisplayAttribute 一个道理）。
#define DisplayForeground 0
#define DisplayBackground 15

namespace {

constexpr unsigned glyph_stride = 32;   // 字符发生器里每个字符占 32 字节

} // namespace

GraphicsConsole::GraphicsConsole(Screen &screen, const u8 *font_data):
    scr{screen}, font{font_data} {
    for (unsigned y = 0; y < rows; ++y)
        for (unsigned x = 0; x < columns; ++x) grid[y][x] = ' ';

    // 整屏先铺背景色，避免文字之外还是上一帧/黑色。
    for (unsigned y = 0; y < scr.height(); ++y) {
        auto &row = scr[y];
        for (unsigned x = 0; x < scr.width(); ++x)
            row[x] = Screen::Pixel{DisplayBackground};
    }
}

void GraphicsConsole::draw_cell(unsigned x, unsigned y) {
    if (!font) return;

    const unsigned char ch = static_cast<unsigned char>(grid[y][x]);

    // 可打印 ASCII 用内核内嵌的自制字模，其余字符继续用 VGA 字符发生器。
    const u8 *glyph;
    if (ch >= 0x20 && ch <= 0x7E)
        glyph = font_ascii::glyphs[ch - 0x20];
    else
        glyph = font + static_cast<unsigned>(ch) * glyph_stride;

    const unsigned px = x * 8u;
    const unsigned py = y * 16u;

    for (unsigned r = 0; r < 16; ++r) {
        const u8 bits = glyph[r];
        auto &row = scr[py + r];
        for (unsigned b = 0; b < 8; ++b) {
            const u32 color = (bits & (0x80u >> b)) ? DisplayForeground
                                                    : DisplayBackground;
            row[px + b] = Screen::Pixel{color};
        }
    }
}

void GraphicsConsole::draw_cursor() {
    if (!font) return;

    for (unsigned r = 14; r < 16; ++r) {
        auto &row = scr[cy * 16u + r];
        for (unsigned b = 0; b < 8; ++b)
            row[cx * 8u + b] = Screen::Pixel{DisplayForeground};
    }
    cursor_visible = true;
}

void GraphicsConsole::erase_cursor() {
    if (!cursor_visible) return;
    draw_cell(cx, cy);
    cursor_visible = false;
}

void GraphicsConsole::put(char ch) {
    grid[cy][cx] = ch;
    draw_cell(cx, cy);          // 该格被重画，光标随之消失
    cursor_visible = false;
    ++cx;
    if (cx >= columns) {
        cx = 0;
        newline();
    }
}

void GraphicsConsole::newline() {
    erase_cursor();
    cx = 0;
    ++cy;
    if (cy >= rows) scroll();
}

void GraphicsConsole::scroll() {
    erase_cursor();

    for (unsigned y = 1; y < rows; ++y)
        for (unsigned x = 0; x < columns; ++x) grid[y - 1][x] = grid[y][x];
    for (unsigned x = 0; x < columns; ++x) grid[rows - 1][x] = ' ';

    for (unsigned y = 0; y < rows; ++y)
        for (unsigned x = 0; x < columns; ++x) draw_cell(x, y);

    cy = rows - 1;
    cx = 0;
}

void GraphicsConsole::repaint() {
    for (unsigned y = 0; y < scr.height(); ++y) {
        auto &row = scr[y];
        for (unsigned x = 0; x < scr.width(); ++x)
            row[x] = Screen::Pixel{DisplayBackground};
    }

    for (unsigned y = 0; y < rows; ++y)
        for (unsigned x = 0; x < columns; ++x)
            draw_cell(x, y);

    cursor_visible = false;
    draw_cursor();
    scr.flush();
}

void GraphicsConsole::write(const char *buf, size_t len) {
    if (!buf || len == 0) return;

    // 批量提交：一行里的多个 kout << 不再每次都 flush。
    // 触发点：换行、以空格结尾（提示符/词边界）、单字符输出（交互回显）。
    bool flush_now = false;

    for (size_t i = 0; i < len; ++i) {
        const char ch = buf[i];
        if (ch == '\n') { newline(); flush_now = true; continue; }
        if (ch == '\r') { erase_cursor(); cx = 0; flush_now = true; continue; }
        if (ch == '\b') {
            erase_cursor();
            if (cx > 0) {
                --cx;
                grid[cy][cx] = ' ';
                draw_cell(cx, cy);
            }
            // 单独一个退格只改光标/一个单元格，必须立即提交，
            // 否则要等到下一次换行或普通字符才刷新到屏幕。
            flush_now = true;
            continue;
        }
        put(ch);
    }

    if (buf[len - 1] == ' ') flush_now = true;
    if (len == 1 && buf[0] > ' ' && buf[0] <= '~') flush_now = true;

    draw_cursor();
    if (flush_now) scr.flush();
}
