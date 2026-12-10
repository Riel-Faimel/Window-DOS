#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "out.hpp"
#include "appframe.hpp"
namespace {
using redos::frame;
using redos::rect;
using redos::list_view;
constexpr unsigned max_file = 256 * 1024;
void number(char* out, unsigned cap, unsigned value) {
    char tmp[16];
    unsigned n = 0;
    if (!value) tmp[n++] = '0';
    while (value) { tmp[n++] = static_cast<char>('0' + value % 10); value /= 10; }
    unsigned u = 0;
    while (n && u + 1 < cap) out[u++] = tmp[--n];
    out[u] = '\0';
}
unsigned file_size(const char* path) {
    redos::file f;
    if (!f.open(path)) return ~0u;
    char buf[256];
    const int total = f.list(buf, sizeof buf);
    f.close();
    if (total <= 0) return ~0u;
    return reinterpret_cast<const redos::cluster_entry*>(buf)->size;
}
bool write_file(const char* path, const char* data, unsigned len) {
    redos::file f;
    if (!f.open(path)) return false;
    unsigned done = 0;
    while (done < len) {
        const int put = f.write(data + done, done, len - done);
        if (put <= 0) { f.close(); return false; }
        done += static_cast<unsigned>(put);
    }
    f.close();
    return true;
}
struct editor {
    frame ui;
    list_view files;
    const char* path = "";
    char* data = nullptr;
    unsigned len = 0;
    unsigned cursor = 0;
    unsigned top = 0;
    unsigned left = 0;
    bool dirty = false;
    bool quit_armed = false;
    bool hex = false;
    unsigned nibble = 0;
    char message[48] = {};
    unsigned line_end(unsigned off) const;
    unsigned line_start(unsigned pos) const;
    unsigned line_offset(unsigned line) const;
    void line_col(unsigned pos, unsigned& line, unsigned& col) const;
    void move_line(int delta);
    bool load(const char* file);
    bool save();
    void list_dir();
    void render();
    void render_hex();
    int hex_digit(int key) const;
    void note(const char* text);
    int run(const char* file, bool hex_mode);
};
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
void editor::line_col(unsigned pos, unsigned& line, unsigned& col) const {
    line = 0;
    col = 0;
    for (unsigned i = 0; i < pos && i < len; ++i) {
        if (data[i] == '\n') { ++line; col = 0; }
        else ++col;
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
void editor::note(const char* text) {
    unsigned n = 0;
    for (; text[n] && n + 1 < sizeof message; ++n) message[n] = text[n];
    message[n] = '\0';
}
bool editor::load(const char* file) {
    path = file;
    dirty = false;
    quit_armed = false;
    cursor = 0;
    top = 0;
    left = 0;
    len = 0;
    message[0] = '\0';
    const unsigned size = file_size(path);
    if (size == ~0u) { note("cannot stat file"); return false; }
    if (size > max_file) { note("file too large"); return false; }
    if (!data) data = static_cast<char*>(redos::alloc(max_file));
    if (!data) { note("out of memory"); return false; }
    redos::file f;
    if (!f.open(path)) { note("open failed"); return false; }
    while (len < size) {
        const int got = f.read(data + len, len, size - len);
        if (got <= 0) break;
        len += static_cast<unsigned>(got);
    }
    f.close();
    return true;
}
bool editor::save() {
    char temp[96];
    unsigned dir_end = 0;
    for (unsigned i = 0; path[i]; ++i)
        if (path[i] == '\\') dir_end = i + 1;
    unsigned n = 0;
    for (unsigned i = 0; i < dir_end && n + 1 < sizeof temp; ++i) temp[n++] = path[i];
    const char name[] = "EDIT.TMP";
    for (unsigned i = 0; name[i] && n + 1 < sizeof temp; ++i) temp[n++] = name[i];
    temp[n] = '\0';
    redos::cluster_delete(temp);
    if (redos::cluster_create(temp, 0) != 0) { note("temp create failed"); return false; }
    if (!write_file(temp, data, len) || file_size(temp) != len) {
        redos::cluster_delete(temp);
        note("temp write failed");
        return false;
    }
    redos::cluster_delete(path);
    if (redos::cluster_create(path, 0) != 0) { note("create failed; data in EDIT.TMP"); return false; }
    if (!write_file(path, data, len) || file_size(path) != len) {
        note("write failed; data in EDIT.TMP");
        return false;
    }
    redos::cluster_delete(temp);
    dirty = false;
    quit_armed = false;
    note("saved");
    return true;
}
void editor::list_dir() {
    files.reset();
    char dir[96];
    unsigned dir_end = 0;
    for (unsigned i = 0; path[i]; ++i)
        if (path[i] == '\\') dir_end = i + 1;
    unsigned n = 0;
    if (!dir_end) { dir[n++] = 'B'; dir[n++] = ':'; dir[n++] = '\\'; }
    for (unsigned i = 0; i < dir_end && n + 1 < sizeof dir; ++i) dir[n++] = path[i];
    dir[n] = '\0';
    redos::file f;
    if (!f.open(dir)) return;
    char buf[2048];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) { f.close(); return; }
    const char* at = buf;
    const char* end = buf + sizeof buf;
    for (int i = 0; i < total; ++i) {
        if (at + sizeof(redos::cluster_entry) > end) break;
        const auto* e = reinterpret_cast<const redos::cluster_entry*>(at);
        if (!(i == 0 && (e->attr & redos::attr_directory))) {
            char name[40];
            unsigned k = e->name_len;
            if (k > sizeof name - 1) k = sizeof name - 1;
            for (unsigned j = 0; j < k; ++j) name[j] = (*e)[j];
            name[k] = '\0';
            if (e->attr & redos::attr_directory) {
                if (k + 1 < sizeof name) { name[k++] = '\\'; name[k] = '\0'; }
            }
            files.add(name, e->attr, e->size);
        }
        at = reinterpret_cast<const char*>(e->next());
    }
    f.close();
}
#include "edit_render.inc"
int editor::hex_digit(int key) const {
    if (key >= '0' && key <= '9') return key - '0';
    if (key >= 'a' && key <= 'f') return key - 'a' + 10;
    if (key >= 'A' && key <= 'F') return key - 'A' + 10;
    return -1;
}
void editor::render_hex() {
    const rect center = ui.center();
    const rect right = ui.right();
    const unsigned line = cursor / 16;
    if (line * 16 < top) top = line * 16;
    if (line >= top / 16 + center.h) top = (line - center.h + 1) * 16;
    char title[96];
    unsigned n = 0;
    const char* tag = " edit  ";
    for (unsigned i = 0; tag[i]; ++i) title[n++] = tag[i];
    for (unsigned i = 0; path[i] && n + 1 < sizeof title; ++i) title[n++] = path[i];
    title[n] = '\0';
    ui.chrome();
    ui.title(title, dirty ? "[modified]" : "");
    ui.clear(center);
    if (right.has()) ui.clear(right);
    static const char digits[] = "0123456789ABCDEF";
    for (unsigned r = 0; r < center.h; ++r) {
        const unsigned off = top + r * 16;
        if (off >= len) break;
        char head[8];
        for (unsigned k = 0; k < 4; ++k)
            head[k] = digits[(off >> (12 - k * 4)) & 0x0F];
        head[4] = ':';
        head[5] = ' ';
        ui.puts(center.x, center.y + r, head, 6);
        unsigned c = 6;
        for (unsigned i = 0; i < 16 && off + i < len; ++i) {
            const bool at = (off + i == cursor);
            const unsigned fg = at ? redos::ui_bg : redos::ui_fg;
            const unsigned bg = at ? redos::ui_fg : redos::ui_bg;
            const unsigned v = static_cast<unsigned char>(data[off + i]);
            ui.put(center.x + c, center.y + r, digits[v >> 4], fg, bg);
            ui.put(center.x + c + 1, center.y + r, digits[v & 0x0F], fg, bg);
            c += 3;
        }
        if (right.has()) {
            char linebuf[18];
            linebuf[0] = '|';
            for (unsigned i = 0; i < 16; ++i) {
                char ch = ' ';
                if (off + i < len) {
                    ch = data[off + i];
                    if (static_cast<unsigned char>(ch) < 0x20 ||
                        static_cast<unsigned char>(ch) > 0x7E) ch = '.';
                }
                linebuf[1 + i] = ch;
            }
            linebuf[17] = '|';
            for (unsigned i = 0; i < 18; ++i) {
                const bool at = (i >= 1 && i <= 16 && off + i - 1 == cursor);
                ui.put(right.x + i, right.y + r, linebuf[i],
                       at ? redos::ui_bg : redos::ui_fg,
                       at ? redos::ui_fg : redos::ui_bg);
            }
        }
    }
    char foot[96];
    unsigned m = 0;
    const char* keys = " 0-9A-F edit  Ctrl-S save  Ctrl-Q quit ";
    for (unsigned i = 0; keys[i] && m + 1 < sizeof foot; ++i) foot[m++] = keys[i];
    foot[m] = '\0';
    char info[32];
    number(info, sizeof info, cursor);
    ui.footer(foot, info);
    ui.flush();
}
int editor::run(const char* file, bool hex_mode) {
    hex = hex_mode;
    if (!ui.open()) {
        redos::cout << "[edit] screen unavailable\n";
        return 1;
    }
    if (!load(file)) {
        redos::cout << "[edit] " << message << ": '" << file << "'\n";
        ui.close();
        return 1;
    }
    ui.mouse(true);
    if (hex) ui.side_widths(0, 18);
    else ui.side_widths(20, 22);
    files.set_rect(ui.left());
    if (!hex) list_dir();
    while (1) {
        if (hex) render_hex();
        else render();
        ui.mouse_poll();
        const int key = ui.key();
        if (key == 0x13) { save(); continue; }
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
        if (hex) {
            const int digit = hex_digit(key);
            const unsigned rows = ui.center().h;
            if (digit >= 0 && len) {
                if (cursor >= len) cursor = len - 1;
                unsigned v = static_cast<unsigned char>(data[cursor]);
                if (!nibble) {
                    v = (v & 0x0F) | (static_cast<unsigned>(digit) << 4);
                    data[cursor] = static_cast<char>(v);
                    nibble = 1;
                } else {
                    v = (v & 0xF0) | static_cast<unsigned>(digit);
                    data[cursor] = static_cast<char>(v);
                    nibble = 0;
                    if (cursor + 1 < len) ++cursor;
                }
                dirty = true;
            } else {
                nibble = 0;
                if (key == redos::key_left) cursor = cursor ? cursor - 1 : 0;
                else if (key == redos::key_right && cursor + 1 < len) ++cursor;
                else if (key == redos::key_up) cursor = cursor >= 16 ? cursor - 16 : cursor;
                else if (key == redos::key_down) { if (cursor + 16 < len) cursor += 16; }
                else if (key == redos::key_page_up) {
                    const unsigned step = rows * 16;
                    cursor = cursor > step ? cursor - step : 0;
                } else if (key == redos::key_page_down) {
                    const unsigned step = rows * 16;
                    cursor = cursor + step < len ? cursor + step : (len ? len - 1 : 0);
                } else if (key == redos::key_home) cursor = 0;
                else if (key == redos::key_end) cursor = len ? len - 1 : 0;
            }
        } else if (key == redos::key_up) move_line(-1);
        else if (key == redos::key_down) move_line(1);
        else if (key == redos::key_left) { if (cursor) --cursor; }
        else if (key == redos::key_right) { if (cursor < len) ++cursor; }
        else if (key == redos::key_home) cursor = line_start(cursor);
        else if (key == redos::key_end) cursor = line_end(cursor);
        else if (key == redos::key_page_up) move_line(-static_cast<int>(ui.center().h));
        else if (key == redos::key_page_down) move_line(static_cast<int>(ui.center().h));
        else if (key == redos::key_backspace) {
            if (cursor) {
                for (unsigned i = cursor - 1; i + 1 < len; ++i) data[i] = data[i + 1];
                --len;
                --cursor;
                dirty = true;
            }
        } else if (key == redos::key_delete || key == 0x04) {
            if (cursor < len) {
                for (unsigned i = cursor; i + 1 < len; ++i) data[i] = data[i + 1];
                --len;
                dirty = true;
            }
        } else if (key == redos::key_enter) {
            if (len < max_file) {
                for (unsigned i = len; i > cursor; --i) data[i] = data[i - 1];
                data[cursor++] = '\n';
                ++len;
                dirty = true;
            }
        } else if (key == redos::key_tab) {
            for (unsigned i = 0; i < 4; ++i) {
                if (len >= max_file) break;
                for (unsigned j = len; j > cursor; --j) data[j] = data[j - 1];
                data[cursor++] = ' ';
                ++len;
            }
            dirty = true;
        } else if (key >= 0x20 && key <= 0x7E) {
            if (len < max_file) {
                for (unsigned i = len; i > cursor; --i) data[i] = data[i - 1];
                data[cursor++] = static_cast<char>(key);
                ++len;
                dirty = true;
            }
        }
    }
    if (data) redos::free(data);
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
        redos::cout << "usage: edit [-x] FILE\n";
        return 1;
    }
    static editor app;
    return app.run(path, hex);
}
