#include "start.hpp"
#include "read.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "console.hpp"
#include "out.hpp"

namespace {

using redos::console;

constexpr unsigned max_file = 512 * 1024;
constexpr unsigned max_rows = 64;

unsigned file_size(redos::file &f) {
    char buf[256];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) return 0;

    const auto *e = reinterpret_cast<const redos::cluster_entry *>(buf);
    return e->size;
}

class pager {
public:
    int run(const char *file, bool hex_mode);

private:
    console ui;
    redos::pipe kbd;
    const char *path = "";
    char *data = nullptr;
    unsigned size = 0;
    unsigned top = 0;
    unsigned row_count = 0;
    bool hex = false;
    unsigned row_off[max_rows + 1] = {};

    unsigned next_row(unsigned off, unsigned width) const;
    unsigned prev_row(unsigned off, unsigned width) const;
    unsigned advance(unsigned off, unsigned count, unsigned width) const;
    unsigned rewind(unsigned off, unsigned count, unsigned width) const;

    unsigned layout();
    void draw_text_row(unsigned row, unsigned from, unsigned to);
    void draw_hex_row(unsigned row, unsigned off);
    void render_text();
    void render_hex();
    void title(const char *tag);
};

unsigned pager::next_row(unsigned off, unsigned width) const {
    unsigned col = 0;
    while (off < size && data[off] != '\n' && col < width) {
        ++off;
        ++col;
    }
    if (off < size && data[off] == '\n') ++off;
    return off;
}

unsigned pager::prev_row(unsigned off, unsigned width) const {
    unsigned cur = 0;
    while (cur < off) {
        const unsigned next = next_row(cur, width);
        if (next >= off) return cur;
        cur = next;
    }
    return 0;
}

unsigned pager::advance(unsigned off, unsigned count, unsigned width) const {
    while (count--) {
        const unsigned next = next_row(off, width);
        if (next == off) break;
        off = next;
    }
    return off;
}

unsigned pager::rewind(unsigned off, unsigned count, unsigned width) const {
    if (!count) return off;

    unsigned history[max_rows];
    unsigned count_seen = 0;
    unsigned cur = 0;

    while (cur < off) {
        history[count_seen % count] = cur;
        ++count_seen;
        const unsigned next = next_row(cur, width);
        if (next >= off) break;
        cur = next;
    }

    if (count_seen < count) return 0;
    return history[(count_seen - count) % count];
}

unsigned pager::layout() {
    const unsigned width = ui.columns();
    unsigned off = top;
    unsigned row = 0;

    while (row < ui.body_rows()) {
        row_off[row] = off;
        if (off >= size) break;
        off = next_row(off, width);
        ++row;
    }

    row_off[row < max_rows ? row : max_rows] = off;
    row_count = row;
    return row;
}

void pager::draw_text_row(unsigned row, unsigned from, unsigned to) {
    const unsigned width = ui.columns();
    unsigned col = 0;

    for (unsigned i = from; i < to && col < width; ++i) {
        char ch = data[i];
        if (ch == '\n') break;
        if (ch == '\r') continue;
        if (ch == '\t') ch = ' ';
        const unsigned byte = static_cast<unsigned char>(ch);
        if (byte < 0x20 || byte > 0x7E) ch = '.';
        ui.put(console::body_top + row, col++, ch, redos::ui_fg, redos::ui_bg);
    }
}

void pager::draw_hex_row(unsigned row, unsigned off) {
    char line[80];
    unsigned n = 0;

    n = redos::append_hex(line, sizeof line, 0, off, 4);
    n = redos::append(line, sizeof line, n, ": ");

    for (unsigned i = 0; i < 16; ++i) {
        if (off + i < size) {
            n = redos::append_hex(line, sizeof line, n,
                                  static_cast<unsigned char>(data[off + i]), 2);
        } else {
            n = redos::append(line, sizeof line, n, "  ");
        }
        n = redos::append(line, sizeof line, n, " ");
    }

    n = redos::append(line, sizeof line, n, "|");
    for (unsigned i = 0; i < 16 && off + i < size; ++i) {
        const unsigned char c = static_cast<unsigned char>(data[off + i]);
        line[n++] = (c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : '.';
    }
    line[n] = '\0';

    ui.puts(console::body_top + row, 0, line, n,
            redos::ui_fg, redos::ui_bg);
}

void pager::title(const char *tag) {
    char line[128];
    unsigned n = 0;

    n = redos::append(line, sizeof line, n, " read  ");
    n = redos::append(line, sizeof line, n, path);
    n = redos::append(line, sizeof line, n, tag);
    ui.bar(0, line);
}

void pager::render_text() {
    const unsigned rows = ui.body_rows();
    layout();

    for (unsigned r = 0; r < rows; ++r) {
        if (r < row_count) {
            draw_text_row(r, row_off[r], row_off[r + 1]);
        } else {
            ui.fill(console::body_top + r, 0, ui.columns(), ' ',
                    redos::ui_fg, redos::ui_bg);
        }
    }

    char status[96];
    unsigned n = 0;
    n = redos::append(status, sizeof status, n, " ");
    n = redos::append_uint(status, sizeof status, n,
                           size ? top * 100 / size : 100);
    n = redos::append(status, sizeof status, n, "%  ");
    n = redos::append_uint(status, sizeof status, n, top);
    n = redos::append(status, sizeof status, n, "/");
    n = redos::append_uint(status, sizeof status, n, size);
    n = redos::append(status, sizeof status, n, "  arrows PgUp/PgDn Home/End  q quit");
    ui.bar(ui.rows() - 1, status);
}

void pager::render_hex() {
    const unsigned rows = ui.body_rows();
    const unsigned total_lines = (size + 15) / 16;

    for (unsigned r = 0; r < rows; ++r) {
        const unsigned off = top + r * 16;
        if (off < size) {
            draw_hex_row(r, off);
        } else {
            ui.fill(console::body_top + r, 0, ui.columns(), ' ',
                    redos::ui_fg, redos::ui_bg);
        }
    }

    char status[96];
    unsigned n = 0;
    n = redos::append(status, sizeof status, n, " hex  line ");
    n = redos::append_uint(status, sizeof status, n, top / 16 + 1);
    n = redos::append(status, sizeof status, n, "/");
    n = redos::append_uint(status, sizeof status, n, total_lines ? total_lines : 1);
    n = redos::append(status, sizeof status, n, "  0x");
    n = redos::append_hex(status, sizeof status, n, top, 4);
    n = redos::append(status, sizeof status, n, "  arrows PgUp/PgDn  q quit");
    ui.bar(ui.rows() - 1, status);
}

int pager::run(const char *file, bool hex_mode) {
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
        redos::cout << "[read] file too large: " << size << " bytes\n";
        return 1;
    }

    data = static_cast<char *>(redos::alloc(size ? size : 1));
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
        redos::free(data);
        data = nullptr;
        redos::cout << "[read] screen unavailable\n";
        return 1;
    }

    if (!kbd.open("kbd")) {
        ui.close();
        redos::free(data);
        data = nullptr;
        redos::cout << "[read] no kbd\n";
        return 1;
    }

    while (1) {
        ui.clear();
        title(hex ? "  [hex]" : "");
        if (hex) render_hex();
        else render_text();
        ui.flush();

        const int key = redos::read_key(kbd);
        if (key == 'q' || key == redos::key_escape) break;

        if (hex) {
            const unsigned rows = ui.body_rows();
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
            const unsigned width = ui.columns();
            const unsigned rows = ui.body_rows();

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
    kbd.close();
    ui.close();
    return 0;
}

} // namespace

int read_file(const char *path, bool hex) {
    pager p;
    return p.run(path, hex);
}

int main(unsigned argc, char **argv) {
    bool hex = false;
    const char *path = nullptr;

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

    return read_file(path, hex);
}
