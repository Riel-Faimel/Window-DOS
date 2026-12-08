#include "start.hpp"
#include "syscall.hpp"
#include "edit.hpp"
#include "out.hpp"
#include "line.hpp"
#include "hexdump.hpp"

namespace {

using redos::cout;

constexpr unsigned max_cols = 64;
constexpr unsigned page_lines = 16;
constexpr unsigned io_block = 128;

char plines[page_lines][max_cols];
unsigned pcount = 0;
unsigned pfirst = 0;
unsigned pstart = 0;
unsigned pend = 0;

struct Cursor {
    redos::file *f;
    unsigned limit;
    unsigned pos;
    char buf[io_block];
    unsigned len;
    unsigned at;

    Cursor(redos::file &file, unsigned size): f{&file}, limit{size}, pos{0}, len{0}, at{0} {}

    bool get(char &c) {
        if (at == len) {
            if (pos >= limit) return false;

            unsigned n = limit - pos;
            if (n > io_block) n = io_block;

            const int got = f->read(buf, pos, n);
            if (got <= 0) return false;

            len = static_cast<unsigned>(got);
            at = 0;
        }

        c = buf[at++];
        ++pos;
        return true;
    }
};

unsigned line_len(const char *s) {
    unsigned n = 0;
    while (n < max_cols && s[n]) ++n;
    return n;
}

void copy_into(char *line, const char *src) {
    unsigned n = 0;
    while (src[n] && n + 1 < max_cols) {
        line[n] = src[n];
        ++n;
    }
    line[n] = '\0';
}

unsigned parse_num(const char *s) {
    while (*s == ' ') ++s;

    unsigned n = 0;
    while (*s >= '0' && *s <= '9') {
        n = n * 10 + static_cast<unsigned>(*s - '0');
        ++s;
    }
    return n;
}

unsigned count_lines(redos::file &f, unsigned size) {
    Cursor c{f, size};
    char ch;
    char last = 0;
    unsigned n = 0;

    while (c.get(ch)) {
        if (ch == '\n') ++n;
        last = ch;
    }

    if (size && last != '\n') ++n;
    return n;
}

bool load_page(redos::file &f, unsigned size, unsigned first) {
    const unsigned total = count_lines(f, size);

    pcount = 0;
    pfirst = 0;
    pstart = 0;
    pend = 0;

    if (!total) return true;

    if (first >= total) {
        const unsigned pages = (total + page_lines - 1) / page_lines;
        first = (pages - 1) * page_lines;
    }

    Cursor c{f, size};

    for (unsigned n = 0; n < first; ) {
        char ch;
        if (!c.get(ch)) break;
        if (ch == '\n') ++n;
    }

    pfirst = first;
    pstart = c.pos;

    while (pcount < page_lines) {
        char ch;
        if (!c.get(ch)) break;

        unsigned n = 0;
        bool ended = false;

        while (ch != '\n') {
            if (n + 1 < max_cols) plines[pcount][n++] = ch;
            if (!c.get(ch)) { ended = true; break; }
        }

        plines[pcount][n] = '\0';
        ++pcount;
        pend = c.pos;

        if (ended) break;
    }

    return true;
}

void show_page() {
    for (unsigned i = 0; i < pcount; ++i) {
        cout << ' ' << pfirst + i + 1 << "| " << plines[i] << '\n';
    }
}

bool save_page(redos::file &f, unsigned &size) {
    unsigned newlen = 0;
    for (unsigned i = 0; i < pcount; ++i) newlen += line_len(plines[i]) + 1;

    const unsigned oldlen = pend - pstart;
    const unsigned tail = size - pend;

    char blk[io_block];

    if (newlen > oldlen) {
        const unsigned delta = newlen - oldlen;
        unsigned left = tail;

        while (left) {
            const unsigned n = (left > io_block) ? io_block : left;
            const unsigned from = pend + left - n;

            if (f.read(blk, from, n) != static_cast<int>(n)) return false;
            if (f.write(blk, from + delta, n) < 0) return false;

            left -= n;
        }

        size += delta;
    } else if (newlen < oldlen) {
        const unsigned delta = oldlen - newlen;
        unsigned done = 0;

        while (done < tail) {
            unsigned n = tail - done;
            if (n > io_block) n = io_block;

            if (f.read(blk, pend + done, n) != static_cast<int>(n)) return false;
            if (f.write(blk, pend + done - delta, n) < 0) return false;

            done += n;
        }

        for (unsigned i = size - delta; i < size; ++i) {
            if (f.write("\n", i, 1) < 0) return false;
        }

        size -= delta;
    }

    unsigned at = pstart;

    for (unsigned i = 0; i < pcount; ++i) {
        const unsigned n = line_len(plines[i]);

        if (n && f.write(plines[i], at, n) < 0) return false;
        at += n;

        if (f.write("\n", at, 1) < 0) return false;
        at += 1;
    }

    pend = at;
    return true;
}

void text_file(redos::file &f, redos::pipe &kbd, const char *path, unsigned size) {
    unsigned fsize = size;

    if (!load_page(f, fsize, 0)) { cout << "[edit] read failed\n"; return; }

    cout << "[edit] " << path << "  " << fsize << " bytes\n";
    show_page();
    cout << " e N=edit  a=append  d N=delete  l [N]=list  w=write  q=quit\n";

    bool dirty = false;
    char cmd[64];

    while(1) {
        cout << "> ";
        redos::read_line(kbd, cmd, sizeof cmd);

        const char *p = cmd;
        while (*p == ' ') ++p;
        if (!*p) continue;

        if (*p == 'q') {
            if (dirty) { cout << "[edit] not written, use w\n"; continue; }
            break;
        }

        if (*p == 'w') {
            if (!dirty) { cout << "[edit] no change\n"; continue; }
            if (save_page(f, fsize)) { dirty = false; cout << "[edit] wrote\n"; }
            continue;
        }

        if (*p == 'l') {
            ++p;

            if (dirty && !save_page(f, fsize)) continue;
            dirty = false;

            unsigned n = parse_num(p);
            if (n) --n;

            if (!load_page(f, fsize, n)) { cout << "[edit] read failed\n"; continue; }
            show_page();
            continue;
        }

        if (*p == 'a') {
            if (pcount >= page_lines) { cout << "[edit] page full, use w\n"; continue; }

            cout << "+| ";
            redos::read_line(kbd, cmd, sizeof cmd);

            if (*cmd) {
                copy_into(plines[pcount], cmd);
                ++pcount;
                dirty = true;
                show_page();
            }
            continue;
        }

        if (*p == 'd') {
            const unsigned n = parse_num(p + 1);
            if (n <= pfirst || n > pfirst + pcount) {
                cout << "[edit] no line " << n << '\n';
                continue;
            }

            const unsigned at = n - pfirst - 1;
            for (unsigned i = at; i + 1 < pcount; ++i) copy_into(plines[i], plines[i + 1]);
            --pcount;
            dirty = true;
            show_page();
            continue;
        }

        const unsigned n = (*p == 'e') ? parse_num(p + 1) : parse_num(p);
        if (n > pfirst && n <= pfirst + pcount) {
            const unsigned at = n - pfirst - 1;

            cout << ' ' << n << "| " << plines[at] << '\n' << "new: ";
            redos::read_line(kbd, cmd, sizeof cmd);

            if (*cmd) {
                copy_into(plines[at], cmd);
                dirty = true;
                show_page();
            }
            continue;
        }

        cout << "[edit] ?\n";
    }
}

unsigned parse_hex(const char *&s) {
    while (*s == ' ') ++s;

    unsigned v = 0;
    bool any = false;

    while(1) {
        unsigned d = 16;
        if (*s >= '0' && *s <= '9') d = static_cast<unsigned>(*s - '0');
        else if (*s >= 'a' && *s <= 'f') d = static_cast<unsigned>(*s - 'a' + 10);
        else if (*s >= 'A' && *s <= 'F') d = static_cast<unsigned>(*s - 'A' + 10);
        if (d >= 16) break;

        v = v * 16 + d;
        any = true;
        ++s;
    }

    return any ? v : (unsigned)-1;
}

constexpr unsigned hex_page = 16 * 16;

void show_page(const char *page, unsigned base, unsigned len) {
    for (unsigned at = 0; at < len; at += 16) {
        unsigned n = len - at;
        if (n > 16) n = 16;
        redos::print_hex_line(page + at, base + at, n);
    }
}

void show_line(const char *page, unsigned base, unsigned len, unsigned at) {
    const unsigned start = at - (at % 16);
    const unsigned in = start - base;

    unsigned n = (len > in) ? len - in : 0;
    if (n > 16) n = 16;

    redos::print_hex_line(page + in, start, n);
}

bool load_page(redos::file &f, char *page, unsigned &base, unsigned &len, unsigned at) {
    base = at - (at % hex_page);

    const int got = f.read(page, base, hex_page);
    len = (got > 0) ? static_cast<unsigned>(got) : 0;

    return got >= 0;
}

bool save_page(redos::file &f, const char *page, unsigned base, unsigned len) {
    const int put = f.write(page, base, len);
    if (put < 0) { cout << "[edit] write failed\n"; return false; }

    cout << "[edit] wrote " << static_cast<unsigned>(put) << " bytes\n";
    return true;
}

void hex_file(redos::file &f, redos::pipe &kbd, const char *path, unsigned size) {
    char page[hex_page];
    unsigned base = 0;
    unsigned len = 0;
    bool dirty = false;

    if (!load_page(f, page, base, len, 0)) { cout << "[edit] read failed\n"; return; }

    cout << "[edit] " << path << "  " << size << " bytes  (hex)\n";
    show_page(page, base, len);
    cout << " l OFF=list  OFF BYTE...=poke  w=write  q=quit\n";

    char cmd[64];

    while(1) {
        cout << "> ";
        redos::read_line(kbd, cmd, sizeof cmd);

        const char *p = cmd;
        while (*p == ' ') ++p;
        if (!*p) continue;

        if (*p == 'q') {
            if (dirty) { cout << "[edit] not written, use w\n"; continue; }
            break;
        }

        if (*p == 'w') {
            if (!dirty) { cout << "[edit] no change\n"; continue; }
            if (save_page(f, page, base, len)) dirty = false;
            continue;
        }

        const bool list = (*p == 'l');
        if (list) ++p;

        unsigned at = parse_hex(p);
        if (at == (unsigned)-1) {
            if (!list) { cout << "[edit] ?\n"; continue; }
            at = base;
        }

        if (at > size) { cout << "[edit] beyond end\n"; continue; }

        if (at < base || at >= base + len) {
            if (dirty && !save_page(f, page, base, len)) continue;
            dirty = false;

            if (!load_page(f, page, base, len, at)) { cout << "[edit] read failed\n"; continue; }
        }

        if (list) { show_page(page, base, len); continue; }

        const unsigned first = at;
        bool touched = false;

        while(1) {
            const unsigned b = parse_hex(p);
            if (b == (unsigned)-1 || b > 0xFF) break;

            if (at < base || at >= base + len) {
                if (dirty && !save_page(f, page, base, len)) break;
                dirty = false;

                if (!load_page(f, page, base, len, at)) break;
            }

            page[at - base] = static_cast<char>(b);
            if (at - base >= len) {
                for (unsigned i = len; i < at - base; ++i) page[i] = 0;
                len = at - base + 1;
            }
            dirty = true;
            touched = true;
            ++at;
        }

        if (!touched) { cout << "[edit] need bytes, e.g. 10 FF\n"; continue; }

        show_line(page, base, len, first);
    }
}

}

void edit_file(redos::file &f, redos::pipe &kbd, const char *path, unsigned size, bool hex) {
    if (hex) hex_file(f, kbd, path, size);
    else text_file(f, kbd, path, size);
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

    redos::pipe kbd;
    if (!kbd.open("kbd")) {
        redos::cout << "[edit] no kbd\n";
        return 1;
    }

    redos::file f;
    if (!f.open(path)) {
        redos::cout << "[edit] open failed: '" << path << "'\n";
        return 1;
    }

    char buf[256];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) {
        redos::cout << "[edit] list failed\n";
        f.close();
        return 1;
    }

    const auto *self = reinterpret_cast<const redos::cluster_entry *>(buf);
    if (self->attr & redos::attr_directory) {
        redos::cout << "[edit] not a file: '" << path << "'\n";
        f.close();
        return 1;
    }

    edit_file(f, kbd, path, self->size, hex);

    f.close();
    return 0;
}
