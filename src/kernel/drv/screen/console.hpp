#ifndef __kernel_drv_screen_console_hpp
#define __kernel_drv_screen_console_hpp

#include <global/type.hpp>
#include <interface/srvdev/screen.hpp>
#include <stdio>

/**
 * 把 Screen 当成 80x30 的字符控制台用。
 *
 * 字体是 8x16、每字符 32 字节 stride（VGA 字符发生器的布局），
 * 由 VGA 驱动在切模式后从 plane 2 复制出来再传进来。
 */
class GraphicsConsole final : public OBackend {
public:
    static constexpr unsigned columns = 80;
    static constexpr unsigned rows = 30;

private:
    Screen &scr;
    const u8 *font;
    char grid[rows][columns] = {};
    unsigned cx = 0;
    unsigned cy = 0;
    bool cursor_visible = false;

    void draw_cell(unsigned x, unsigned y);
    void draw_cursor();
    void erase_cursor();
    void put(char ch);
    void newline();
    void scroll();

public:
    GraphicsConsole(Screen &screen, const u8 *font_data);
    void write(const char *buf, size_t len) override;

    /** 整屏重画：图形窗口关闭后把控制台内容恢复回来。 */
    void repaint();
};

#endif
