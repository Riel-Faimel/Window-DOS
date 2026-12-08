#ifndef __app_include_screen_hpp
#define __app_include_screen_hpp

namespace redos {

/** mode 12h 的 16 色 EGA 调色板索引。 */
enum screen_color : unsigned {
    black = 0,
    blue,
    green,
    cyan,
    red,
    magenta,
    brown,
    light_gray,
    dark_gray,
    light_blue,
    light_green,
    light_cyan,
    light_red,
    light_magenta,
    yellow,
    white,
};

class screen {
public:
    screen() = default;
    ~screen();

    screen(const screen &) = delete;
    screen &operator = (const screen &) = delete;

    bool open(const char *name = "screen");
    void close();

    bool valid() const { return handle_ != 0; }
    unsigned width() const { return width_; }
    unsigned height() const { return height_; }
    unsigned char *pixels() { return pixels_; }

    void clear(unsigned color = 0);
    void pixel(unsigned x, unsigned y, unsigned color);
    void rect(unsigned x, unsigned y, unsigned w, unsigned h, unsigned color);
    void frame_rect(unsigned x, unsigned y, unsigned w, unsigned h, unsigned color);
    void line(int x0, int y0, int x1, int y1, unsigned color);
    void circle(int cx, int cy, int radius, unsigned color);

    /** 提交自上次 flush 以来画过的区域。 */
    bool flush();

    /** 直接提交指定区域（用于自己写 pixels() 的情况）。 */
    bool flush(unsigned x, unsigned y, unsigned w, unsigned h);

    /** 等一帧，限制游戏循环速度。 */
    void wait();

private:
    unsigned handle_ = 0;
    unsigned width_ = 0;
    unsigned height_ = 0;
    unsigned char *pixels_ = nullptr;

    unsigned dirty_x0_ = 0;
    unsigned dirty_y0_ = 0;
    unsigned dirty_x1_ = 0;
    unsigned dirty_y1_ = 0;
    bool dirty_ = false;

    void mark(unsigned x0, unsigned y0, unsigned x1, unsigned y1);
};

}

#endif
