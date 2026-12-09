#include "start.hpp"
#include "edit.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "console.hpp"
#include "out.hpp"

namespace {

using redos::console;

constexpr unsigned max_file = 256 * 1024;

unsigned file_size(const char *path) {
    redos::file f;
    if (!f.open(path)) return ~0u;

    unsigned size = 0;
    unsigned attr = 0;
    if (!f.stat(size, attr) || (attr & redos::attr_directory)) return ~0u;

    return size;
}

bool write_file(const char *path, const char *data, unsigned len) {
    redos::file f;
    if (!f.open(path)) return false;

    unsigned done = 0;
    while (done < len) {
        const int put = f.write(data + done, done, len - done);
        if (put <= 0) {
            f.close();
            return false;
        }
        done += static_cast<unsigned>(put);
    }

    f.close();
    return true;
}

bool same_path(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++;
        char cb = *b++;
        if (ca == '/') ca = '\\';
        if (cb == '/') cb = '\\';
        if (ca >= 'a' && ca <= 'z') ca = static_cast<char>(ca - 'a' + 'A');
        if (cb >= 'a' && cb <= 'z') cb = static_cast<char>(cb - 'a' + 'A');
        if (ca != cb) return false;
    }
    return !*a && !*b;
}

class editor {
public:
    int run(const char *file, bool hex_mode);

private:
    console ui;
    redos::pipe kbd;
    const char *path = "";
    char *data = nullptr;
    unsigned len = 0;
    unsigned cap = 0;
    unsigned cursor = 0;
    unsigned top = 0;
    unsigned left = 0;
    bool dirty = false;
    bool hex = false;
    bool quit_armed = false;
    unsigned nibble = 0;
    char message[48] = "";

    bool load();
    bool save();
    void build_temp(char *out, unsigned out_cap, const char *name) const;
    void note(const char *s);

    unsigned line_end(unsigned off) const;
    unsigned line_start(unsigned pos) const;
    unsigned line_offset(unsigned line) const;
    void line_col(unsigned pos, unsigned &line, unsigned &col) const;
    void move_line(int delta);
    void move_page(int pages);
    bool insert(char c);
    void erase(unsigned at);

    void title();
    void status(const char *extra);
    void render_text();
    void render_hex();
    int text_key(int key);
    int hex_key(int key);
    int hex_digit(int key) const;
};

bool editor::load() {
    const unsigned size = file_size(path);
    if (size == ~0u) {
        note("cannot stat file");
        return false;
    }
    if (size > max_file) {
        note("file too large");
        return false;
    }

    data = static_cast<char *>(redos::alloc(max_file));
    if (!data) {
        note("out of memory");
        return false;
    }
    cap = max_file;
    len = 0;

    redos::file f;
    if (!f.open(path)) {
        note("open failed");
        return false;
    }

    while (len < size) {
        const int got = f.read(data + len, len, size - len);
        if (got <= 0) break;
        len += static_cast<unsigned>(got);
    }
    f.close();

    if (len != size) {
        note("short read");
        return false;
    }
    return true;
}

void editor::build_temp(char *out, unsigned out_cap, const char *name) const {
    unsigned dir_end = 0;
    for (unsigned i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') dir_end = i + 1;

    unsigned n = 0;
    for (unsigned i = 0; i < dir_end && n + 1 < out_cap; ++i) out[n++] = path[i];
    for (unsigned i = 0; name[i] && n + 1 < out_cap; ++i) out[n++] = name[i];
    out[n] = '\0';
}

bool editor::save() {
    char temp[320];
    char temp_name[16];

    // Never let the temp file alias the file being saved: if path is
    // EDIT.TMP, the final cleanup would delete the file just written.
    unsigned seq = 0;
    for (;;) {
        if (!seq) {
            static const char base_name[] = "EDIT.TMP";
            for (unsigned i = 0; i < sizeof temp_name; ++i) temp_name[i] = '\0';
            for (unsigned i = 0; base_name[i] && i + 1 < sizeof temp_name; ++i)
                temp_name[i] = base_name[i];
        } else {
            temp_name[0] = 'E';
            temp_name[1] = 'D';
            temp_name[2] = 'I';
            temp_name[3] = 'T';
            temp_name[4] = static_cast<char>('0' + seq);
            temp_name[5] = '.';
            temp_name[6] = 'T';
            temp_name[7] = 'M';
            temp_name[8] = 'P';
            temp_name[9] = '\0';
        }

        build_temp(temp, sizeof temp, temp_name);
        if (!same_path(temp, path)) break;

        if (seq == 9) {
            note("no temp name");
            return false;
        }
        ++seq;
    }

    redos::cluster_delete(temp);
    if (redos::cluster_create(temp, 0) != 0) {
        note("temp create failed");
        return false;
    }

    if (!write_file(temp, data, len) || file_size(temp) != len) {
        redos::cluster_delete(temp);
        note("temp write failed");
        return false;
    }

    redos::cluster_delete(path);
    if (redos::cluster_create(path, 0) != 0) {
        note("create failed; data kept in EDIT.TMP");
        return false;
    }

    if (!write_file(path, data, len) || file_size(path) != len) {
        note("write failed; data kept in EDIT.TMP");
        return false;
    }

    redos::cluster_delete(temp);
    dirty = false;
    quit_armed = false;
    note("saved");
    return true;
}

void editor::note(const char *s) {
    redos::append(message, sizeof message, 0, s);
}

unsigned editor::line_end(unsigned off) const {
    while (off < len && data[off] != '\n') ++off;
    return off;
}

unsigned editor::line_start(unsigned pos) const {
    while (pos > 0 && data[pos - 1] != '\n') --pos;
    return pos;
}

unsigned editor::line_offset(unsigned line) const {
    unsigned off = 0;
    while (line && off < len) {
        off = line_end(off);
        if (off < len) ++off;
        --line;
    }
    return off;
}

void editor::line_col(unsigned pos, unsigned &line, unsigned &col) const {
    line = 0;
    col = 0;
    for (unsigned i = 0; i < pos && i < len; ++i) {
        if (data[i] == '\n') {
            ++line;
            col = 0;
        } else {
            ++col;
        }
    }
}

void editor::move_line(int delta) {
    unsigned line = 0, col = 0;
    line_col(cursor, line, col);

    long target = static_cast<long>(line) + delta;
    if (target < 0) target = 0;

    const unsigned off = line_offset(static_cast<unsigned>(target));
    const unsigned length = line_end(off) - off;
    cursor = off + (col < length ? col : length);
}

void editor::move_page(int pages) {
    move_line(static_cast<int>(ui.body_rows()) * pages);
}

bool editor::insert(char c) {
    if (len >= cap) {
        note("buffer full");
        return false;
    }

    for (unsigned i = len; i > cursor; --i) data[i] = data[i - 1];
    data[cursor++] = c;
    ++len;
    dirty = true;
    quit_armed = false;
    return true;
}

void editor::erase(unsigned at) {
    if (at >= len) return;

    for (unsigned i = at; i + 1 < len; ++i) data[i] = data[i + 1];
    --len;
    dirty = true;
    quit_armed = false;
}

void editor::title() {
    char line[128];
    unsigned n = 0;

    n = redos::append(line, sizeof line, n, " edit  ");
    n = redos::append(line, sizeof line, n, path);
    if (dirty) n = redos::append(line, sizeof line, n, "  [modified]");
    if (hex) n = redos::append(line, sizeof line, n, "  [hex]");

    ui.bar(0, line);
}

void editor::status(const char *extra) {
    char line[128];
    unsigned n = 0;

    n = redos::append(line, sizeof line, n, " ");
    n = redos::append(line, sizeof line, n, extra ? extra : "");
    n = redos::append(line, sizeof line, n, "  ");
    n = redos::append_uint(line, sizeof line, n, len);
    n = redos::append(line, sizeof line, n, " bytes  Ctrl-S save  Ctrl-Q quit");

    ui.bar(ui.rows() - 1, line, message);
}

void editor::render_text() {
    unsigned line = 0, col = 0;
    line_col(cursor, line, col);

    const unsigned rows = ui.body_rows();
    const unsigned width = ui.columns();

    if (line < top) top = line;
    if (line >= top + rows) top = line - rows + 1;
    if (col < left) left = col;
    if (col >= left + width) left = col - width + 1;

    ui.clear();
    title();

    for (unsigned r = 0; r < rows; ++r) {
        const unsigned row_line = top + r;
        const unsigned off = line_offset(row_line);
        if (off >= len && row_line != line) continue;

        const unsigned end = line_end(off);
        unsigned c = 0;
        for (unsigned i = off + left; i < end && c < width; ++i, ++c) {
            char ch = data[i];
            const unsigned byte = static_cast<unsigned char>(ch);
            if (ch == '\t') ch = ' ';
            else if (byte < 0x20 || byte > 0x7E) ch = '.';
            ui.put(console::body_top + r, c, ch, redos::ui_fg, redos::ui_bg);
        }

        if (row_line == line && col >= left && col < left + width) {
            char ch = (cursor < len && data[cursor] != '\n') ? data[cursor] : ' ';
            const unsigned byte = static_cast<unsigned char>(ch);
            if (byte < 0x20 || byte > 0x7E) ch = ' ';
            ui.put(console::body_top + r, col - left, ch,
                   redos::ui_bg, redos::ui_fg);
        }
    }

    char info[64];
    unsigned n = 0;
    n = redos::append(info, sizeof info, n, "line ");
    n = redos::append_uint(info, sizeof info, n, line + 1);
    n = redos::append(info, sizeof info, n, "  col ");
    n = redos::append_uint(info, sizeof info, n, col + 1);
    status(info);
}

void editor::render_hex() {
    const unsigned rows = ui.body_rows();
    const unsigned line = cursor / 16;

    if (line * 16 < top) top = line * 16;
    if (line >= top / 16 + rows) top = (line - rows + 1) * 16;

    ui.clear();
    title();

    for (unsigned r = 0; r < rows; ++r) {
        const unsigned off = top + r * 16;
        if (off >= len) continue;

        char head[8];
        unsigned n = redos::append_hex(head, sizeof head, 0, off, 4);
        n = redos::append(head, sizeof head, n, ": ");
        ui.puts(console::body_top + r, 0, head, n,
                redos::ui_fg, redos::ui_bg);

        unsigned c = 6;
        for (unsigned i = 0; i < 16; ++i) {
            if (off + i >= len) break;

            const bool at = (off + i == cursor);
            const unsigned fg = at ? redos::ui_bg : redos::ui_fg;
            const unsigned bg = at ? redos::ui_fg : redos::ui_bg;
            const unsigned value = static_cast<unsigned char>(data[off + i]);
            static const char digits[] = "0123456789ABCDEF";

            ui.put(console::body_top + r, c, digits[value >> 4], fg, bg);
            ui.put(console::body_top + r, c + 1, digits[value & 0x0F], fg, bg);
            c += 3;
        }

        c = 6 + 48 + 1;
        ui.put(console::body_top + r, c - 1, '|', redos::ui_fg, redos::ui_bg);
        for (unsigned i = 0; i < 16 && off + i < len; ++i) {
            const unsigned char byte = static_cast<unsigned char>(data[off + i]);
            char ch = (byte >= 0x20 && byte < 0x7F) ? static_cast<char>(byte) : '.';
            const bool at = (off + i == cursor);
            ui.put(console::body_top + r, c + i, ch,
                   at ? redos::ui_bg : redos::ui_fg,
                   at ? redos::ui_fg : redos::ui_bg);
        }
    }

    char info[64];
    unsigned n = 0;
    n = redos::append(info, sizeof info, n, "offset 0x");
    n = redos::append_hex(info, sizeof info, n, cursor, 4);
    status(info);
}

int editor::hex_digit(int key) const {
    if (key >= '0' && key <= '9') return key - '0';
    if (key >= 'a' && key <= 'f') return key - 'a' + 10;
    if (key >= 'A' && key <= 'F') return key - 'A' + 10;
    return -1;
}

int editor::hex_key(int key) {
    const unsigned rows = ui.body_rows();
    int digit = hex_digit(key);

    if (digit >= 0) {
        if (!len) return 0;
        if (cursor >= len) cursor = len - 1;

        unsigned value = static_cast<unsigned char>(data[cursor]);
        if (nibble == 0) {
            value = (value & 0x0F) | (static_cast<unsigned>(digit) << 4);
            data[cursor] = static_cast<char>(value);
            nibble = 1;
        } else {
            value = (value & 0xF0) | static_cast<unsigned>(digit);
            data[cursor] = static_cast<char>(value);
            nibble = 0;
            if (cursor + 1 < len) ++cursor;
        }
        dirty = true;
        quit_armed = false;
        return 0;
    }

    nibble = 0;

    if (key == redos::key_left) cursor = cursor ? cursor - 1 : 0;
    else if (key == redos::key_right && cursor + 1 < len) ++cursor;
    else if (key == redos::key_up) cursor = cursor >= 16 ? cursor - 16 : cursor;
    else if (key == redos::key_down) {
        if (cursor + 16 < len) cursor += 16;
    } else if (key == redos::key_page_up) {
        const unsigned step = rows * 16;
        cursor = cursor > step ? cursor - step : 0;
    } else if (key == redos::key_page_down) {
        const unsigned step = rows * 16;
        cursor = cursor + step < len ? cursor + step : (len ? len - 1 : 0);
    } else if (key == redos::key_home) {
        cursor = 0;
    } else if (key == redos::key_end) {
        cursor = len ? len - 1 : 0;
    }

    return 0;
}

int editor::text_key(int key) {
    switch (key) {
    case redos::key_left:
        if (cursor) --cursor;
        return 0;
    case redos::key_right:
        if (cursor < len) ++cursor;
        return 0;
    case redos::key_up:
        move_line(-1);
        return 0;
    case redos::key_down:
        move_line(1);
        return 0;
    case redos::key_page_up:
        move_page(-1);
        return 0;
    case redos::key_page_down:
        move_page(1);
        return 0;
    case redos::key_home:
        cursor = line_start(cursor);
        return 0;
    case redos::key_end:
        cursor = line_end(cursor);
        return 0;
    case redos::key_backspace:
        if (cursor) {
            erase(cursor - 1);
            --cursor;
        }
        return 0;
    case redos::key_delete:
    case 0x04:
        erase(cursor);
        return 0;
    case redos::key_enter:
        insert('\n');
        return 0;
    case redos::key_tab:
        for (unsigned i = 0; i < 4; ++i) insert(' ');
        return 0;
    default:
        break;
    }

    if (key >= 0x20 && key <= 0x7E) insert(static_cast<char>(key));
    return 0;
}

int editor::run(const char *file, bool hex_mode) {
    path = file;
    hex = hex_mode;

    if (!load()) {
        if (data) redos::free(data);
        data = nullptr;
        redos::cout << "[edit] " << message << ": '" << path << "'\n";
        return 1;
    }

    if (!ui.open()) {
        redos::free(data);
        data = nullptr;
        redos::cout << "[edit] screen unavailable\n";
        return 1;
    }
    if (!kbd.open("kbd")) {
        ui.close();
        redos::free(data);
        data = nullptr;
        redos::cout << "[edit] no kbd\n";
        return 1;
    }

    while (1) {
        ui.clear();
        if (hex) render_hex();
        else render_text();
        ui.flush();

        const int key = redos::read_key(kbd);

        if (key == 0x13) {
            save();
            continue;
        }

        if (key == 0x11 || key == redos::key_escape) {
            if (dirty && !quit_armed) {
                note("unsaved changes: Ctrl-Q again to quit");
                quit_armed = true;
                continue;
            }
            break;
        }

        quit_armed = false;
        message[0] = '\0';

        if (hex) hex_key(key);
        else text_key(key);
    }

    if (data) redos::free(data);
    kbd.close();
    ui.close();
    return 0;
}

} // namespace

int edit_file(const char *path, bool hex) {
    editor e;
    return e.run(path, hex);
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
        redos::cout << "usage: edit [-x] FILE\n";
        return 1;
    }

    return edit_file(path, hex);
}
