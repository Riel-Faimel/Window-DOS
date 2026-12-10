#include "screen.hpp"
#include "syscall.hpp"

namespace redos {

screen::~screen() {
    close();
}

bool screen::open(const char *name) {
    close();

    handle_ = screen_open(name);
    if (!handle_) return false;

    const unsigned info = screen_info(handle_);
    if (!info) {
        close();
        return false;
    }

    width_ = info >> 16;
    height_ = info & 0xFFFFu;
    if (!width_ || !height_) {
        close();
        return false;
    }

    pixels_ = static_cast<unsigned char *>(alloc(width_ * height_));
    if (!pixels_) {
        close();
        return false;
    }

    clear(black);
    return true;
}

void screen::close() {
    if (handle_) {
        screen_close(handle_);
        handle_ = 0;
    }

    if (pixels_) {
        free(pixels_);
        pixels_ = nullptr;
    }

    width_ = 0;
    height_ = 0;
    dirty_ = false;
}

void screen::mark(unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
    if (!pixels_) return;

    if (x0 > x1) { const unsigned t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { const unsigned t = y0; y0 = y1; y1 = t; }
    if (x0 >= width_ || y0 >= height_) return;

    if (x1 > width_) x1 = width_;
    if (y1 > height_) y1 = height_;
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

void screen::clear(unsigned color) {
    if (!pixels_) return;

    const unsigned char value = static_cast<unsigned char>(color & 0x0Fu);
    for (unsigned i = 0; i < width_ * height_; ++i)
        pixels_[i] = value;

    mark(0, 0, width_, height_);
}

void screen::pixel(unsigned x, unsigned y, unsigned color) {
    if (!pixels_ || x >= width_ || y >= height_) return;

    pixels_[y * width_ + x] = static_cast<unsigned char>(color & 0x0Fu);
    mark(x, y, x + 1, y + 1);
}

void screen::rect(unsigned x, unsigned y, unsigned w, unsigned h, unsigned color) {
    if (!pixels_ || !w || !h) return;

    if (x >= width_ || y >= height_) return;
    if (w > width_ - x) w = width_ - x;
    if (h > height_ - y) h = height_ - y;

    const unsigned char value = static_cast<unsigned char>(color & 0x0Fu);
    for (unsigned row = 0; row < h; ++row)
        for (unsigned col = 0; col < w; ++col)
            pixels_[(y + row) * width_ + x + col] = value;

    mark(x, y, x + w, y + h);
}

void screen::frame_rect(unsigned x, unsigned y, unsigned w, unsigned h, unsigned color) {
    if (!pixels_ || !w || !h) return;

    rect(x, y, w, 1, color);
    if (h > 1) rect(x, y + h - 1, w, 1, color);
    if (h > 2) {
        rect(x, y + 1, 1, h - 2, color);
        if (w > 1) rect(x + w - 1, y + 1, 1, h - 2, color);
    }
}

void screen::line(int x0, int y0, int x1, int y1, unsigned color) {
    const int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    const int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    const int sx = (x0 < x1) ? 1 : -1;
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    while (1) {
        if (x0 >= 0 && y0 >= 0)
            pixel(static_cast<unsigned>(x0), static_cast<unsigned>(y0), color);

        if (x0 == x1 && y0 == y1) break;

        const int e2 = err * 2;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void screen::circle(int cx, int cy, int radius, unsigned color) {
    if (radius < 0) return;

    int x = radius;
    int y = 0;
    int err = 1 - radius;

    while (x >= y) {
        pixel(static_cast<unsigned>(cx + x), static_cast<unsigned>(cy + y), color);
        pixel(static_cast<unsigned>(cx + y), static_cast<unsigned>(cy + x), color);
        pixel(static_cast<unsigned>(cx - y), static_cast<unsigned>(cy + x), color);
        pixel(static_cast<unsigned>(cx - x), static_cast<unsigned>(cy + y), color);
        pixel(static_cast<unsigned>(cx - x), static_cast<unsigned>(cy - y), color);
        pixel(static_cast<unsigned>(cx - y), static_cast<unsigned>(cy - x), color);
        pixel(static_cast<unsigned>(cx + y), static_cast<unsigned>(cy - x), color);
        pixel(static_cast<unsigned>(cx + x), static_cast<unsigned>(cy - y), color);

        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

bool screen::flush() {
    if (!handle_ || !pixels_) return false;
    if (!dirty_) return true;

    const unsigned x = dirty_x0_;
    const unsigned y = dirty_y0_;
    const unsigned w = dirty_x1_ - dirty_x0_;
    const unsigned h = dirty_y1_ - dirty_y0_;

    if (!flush(x, y, w, h)) return false;

    dirty_ = false;
    return true;
}

bool screen::flush(unsigned x, unsigned y, unsigned w, unsigned h) {
    if (!handle_ || !pixels_) return false;
    if (!w || !h) return true;

    if (x >= width_ || y >= height_) return true;
    if (w > width_ - x) w = width_ - x;
    if (h > height_ - y) h = height_ - y;

    return screen_flush(handle_, pixels_, x, y, w, h) == 0;
}

void screen::wait() {
    if (handle_) screen_wait(handle_);
}

}
