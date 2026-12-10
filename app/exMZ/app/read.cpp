#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "out.hpp"
#include "appframe.hpp"

namespace {

using redos::frame;
using redos::rect;

constexpr unsigned max_file = 256 * 1024;

unsigned file_size(redos::file& f) {
    char buf[256];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) return 0;
    return reinterpret_cast<const redos::cluster_entry*>(buf)->size;
}

void number(char* out, unsigned cap, unsigned value) {
    char tmp[16];
    unsigned n = 0;
    if (!value) tmp[n++] = '0';
    while (value) {
        tmp[n++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    unsigned u = 0;
    while (n && u + 1 < cap) out[u++] = tmp[--n];
    out[u] = '\0';
}

struct reader {
    frame ui;
    const char* path = "";
    char* data = nullptr;
    unsigned size = 0;
    unsigned top = 0;
    bool hex = false;
    bool mouse = false;

    unsigned next_row(unsigned off, unsigned width) const;
    unsigned prev_row(unsigned off, unsigned width) const;
    unsigned advance(unsigned off, unsigned count, unsigned width) const;
    unsigned rewind(unsigned off, unsigned count, unsigned width) const;

    void draw_text(const rect& area);
    void draw_hex(const rect& area);
    void draw_ascii(const rect& area);
    void draw_details(const rect& area);
    void draw_status(const char* right);
    int run(const char* file, bool hex_mode);
};

unsigned reader::next_row(unsigned off, unsigned width) const {
    unsigned col = 0;
    while (off < size && data[off] != '\n' && col < width) {
        ++off;
        ++col;
    }
    if (off < size && data[off] == '\n') ++off;
    return off;
}

unsigned reader::prev_row(unsigned off, unsigned width) const {
    unsigned cur = 0;
    while (cur < off) {
        const unsigned next = next_row(cur, width);
        if (next >= off) return cur;
        cur = next;
    }
    return 0;
}

unsigned reader::advance(unsigned off, unsigned count, unsigned width) const {
    while (count--) {
        const unsigned next = next_row(off, width);
        if (next == off) break;
        off = next;
    }
    return off;
}

unsigned reader::rewind(unsigned off, unsigned count, unsigned width) const {
    unsigned history[32];
    unsigned seen = 0;
    unsigned cur = 0;

    while (cur < off) {
        history[seen % count] = cur;
        ++seen;
        const unsigned next = next_row(cur, width);
        if (next >= off) break;
        cur = next;
    }

    if (seen < count) return 0;
    return history[(seen - count) % count];
}

void reader::draw_text(const rect& area) {
    const unsigned width = area.w;
    unsigned off = top;
    unsigned rows = 0;

    ui.clear(area);

    for (unsigned r = 0; r < area.h; ++r) {
        if (off >= size) break;

        unsigned col = 0;
        while (off < size && data[off] != '\n' && col < width) {
            char ch = data[off++];
            if (ch == '\r') continue;
            if (ch == '\t') ch = ' ';
            if (static_cast<unsigned char>(ch) < 0x20) ch = '.';
            ui.put(area.x + col, area.y + r, ch);
            ++col;
        }
        if (off < size && data[off] == '\n') ++off;
        ++rows;
    }

    (void)rows;
}

void reader::draw_hex(const rect& area) {
    static const char digits[] = "0123456789ABCDEF";
    unsigned off = top;

    ui.clear(area);

    for (unsigned r = 0; r < area.h; ++r) {
        if (off >= size) break;

        char line[80];
        unsigned n = 0;
        for (unsigned k = 0; k < 4; ++k) {
            line[n++] = digits[(off >> (12 - k * 4)) & 0x0F];
        }
        line[n++] = ':';
        line[n++] = ' ';

        for (unsigned i = 0; i < 16 && off + i < size; ++i) {
            const unsigned v = static_cast<unsigned char>(data[off + i]);
            line[n++] = digits[v >> 4];
            line[n++] = digits[v & 0x0F];
            line[n++] = ' ';
        }

        if (n > area.w) n = area.w;
        ui.puts(area.x, area.y + r, line, n);
        off += 16;
    }
}

void reader::draw_ascii(const rect& area) {
    if (!area.has()) return;

    ui.clear(area);

    for (unsigned r = 0; r < area.h; ++r) {
        const unsigned off = top + r * 16;
        if (off >= size) break;

        char line[18];
        line[0] = '|';
        for (unsigned i = 0; i < 16; ++i) {
            char ch = ' ';
            if (off + i < size) {
                ch = data[off + i];
                if (static_cast<unsigned char>(ch) < 0x20 ||
                    static_cast<unsigned char>(ch) > 0x7E) ch = '.';
            }
            line[1 + i] = ch;
        }
        line[17] = '|';

        ui.puts(area.x, area.y + r, line, 18);
    }
}

void reader::draw_details(const rect& area) {
    if (!area.has()) return;

    ui.clear(area);

    char num[16];
    unsigned line = area.y;

    ui.puts(area.x, line++, "read", 4);
    ui.puts(area.x, line++, "-----", 5);
    ++line;

    unsigned n = 0;
    while (path[n] && n + 1 < 38) ++n;
    ui.puts(area.x, line++, path, n);
    ++line;

    ui.puts(area.x, line++, "size:", 5);
    number(num, sizeof num, size);
    ui.puts(area.x, line++, num, 12);
    ++line;

    ui.puts(area.x, line++, "offset:", 7);
    number(num, sizeof num, top);
    ui.puts(area.x, line++, num, 12);
    ++line;

    ui.puts(area.x, line++, "mode:", 5);
    ui.puts(area.x, line++, hex ? "hex" : "text", 4);
}

int reader::run(const char* file, bool hex_mode) {
    path = file;
    hex = hex_mode;

    redos::file f;
    if (!f.open(path)) {
        redos::cout << "[read] open failed: '" << path << "'\n";
        return 1;
    }

    size = file_size(f);
    if (size > max_file) {
        f.close();
        redos::cout << "[read] file too large\n";
        return 1;
    }

    data = static_cast<char*>(redos::alloc(size ? size : 1));
    if (!data) {
        f.close();
        redos::cout << "[read] out of memory\n";
        return 1;
    }

    unsigned done = 0;
    while (done < size) {
        const int got = f.read(data + done, done, size - done);
        if (got <= 0) break;
        done += static_cast<unsigned>(got);
    }
    size = done;
    f.close();

    if (!ui.open()) {
        redos::cout << "[read] screen unavailable\n";
        return 1;
    }

    mouse = ui.mouse(true);
    ui.side_widths(0, hex ? 18 : 22);

    while (1) {
        const rect center = ui.center();
        const rect right = ui.right();

        ui.chrome();
        ui.title(" read  ", path);

        if (hex) {
            draw_hex(center);
            draw_ascii(right);
        } else {
            draw_text(center);
            draw_details(right);
        }

        char left[64];
        char right_text[32];
        unsigned n = 0;
        const char* k = " q quit  arrows PgUp/PgDn Home/End ";
        for (unsigned i = 0; k[i] && n + 1 < sizeof left; ++i) left[n++] = k[i];
        left[n] = '\0';

        number(right_text, sizeof right_text,
               size ? top * 100 / size : 100);
        unsigned m = 0;
        char pct[8];
        for (unsigned i = 0; right_text[i] && m + 1 < sizeof pct; ++i) pct[m++] = right_text[i];
        pct[m++] = '%';
        pct[m] = '\0';

        ui.footer(left, pct);
        ui.flush();

        ui.mouse_poll();

        const int key = ui.key();
        if (key == 'q' || key == redos::key_escape) break;

        if (hex) {
            const unsigned rows = center.h;
            const unsigned total = (size + 15) / 16;
            const unsigned last = total > rows ? (total - rows) * 16 : 0;

            if (key == redos::key_down && top + 16 < size) top += 16;
            else if (key == redos::key_up) top = top >= 16 ? top - 16 : 0;
            else if (key == redos::key_page_down) {
                top += rows * 16;
                if (top > last) top = last;
            } else if (key == redos::key_page_up) {
                const unsigned step = rows * 16;
                top = top > step ? top - step : 0;
            } else if (key == redos::key_home) top = 0;
            else if (key == redos::key_end) top = last;
        } else {
            const unsigned width = center.w;
            const unsigned rows = center.h;

            if (key == redos::key_down) {
                const unsigned next = next_row(top, width);
                if (next != top && next <= size) top = next;
            } else if (key == redos::key_up) {
                top = prev_row(top, width);
            } else if (key == redos::key_page_down) {
                top = advance(top, rows, width);
            } else if (key == redos::key_page_up) {
                top = rewind(top, rows, width);
            } else if (key == redos::key_home) {
                top = 0;
            } else if (key == redos::key_end) {
                unsigned t = top;
                while (1) {
                    const unsigned next = advance(t, rows, width);
                    if (next == t) break;
                    t = next;
                }
                top = t;
            }
        }
    }

    redos::free(data);
    data = nullptr;
    ui.close();
    return 0;
}

}

int main(unsigned argc, char** argv) {
    bool hex = false;
    const char* path = nullptr;

    if (argc > 0 && argv && argv[0] && argv[0][0] == '-' && argv[0][1] == 'x') {
        hex = true;
        if (argc > 1) path = argv[1];
    } else if (argc > 0 && argv) {
        path = argv[0];
    }

    if (!path || !*path) {
        redos::cout << "usage: read [-x] FILE\n";
        return 1;
    }

    static reader app;
    return app.run(path, hex);
}
