#include "start.hpp"
#include "read.hpp"
#include "hexdump.hpp"

namespace {

using redos::cout;
using redos::hex;
using redos::print_hex_line;

constexpr unsigned text_rows = 21;
constexpr unsigned text_pages = 64;
constexpr unsigned hex_page = 16 * 16;

char wait_key(redos::pipe &kbd) {
    if (!kbd.valid()) return 'q';

    char c = 0;
    kbd >> c;
    if (c != 0x1B) return c;

    char a = 0;
    kbd >> a;
    if (a != '[') return 0;

    char b = 0;
    kbd >> b;
    if (b == 'A') return 'p';
    if (b == 'B') return 'n';
    return 0;
}

void show_footer(unsigned page, bool end) {
    cout << "    --- page " << page;
    if (end) cout << " (end)";
    cout << "  enter/down=next  b/up=prev  q=quit ---\n";
}

void print_text(redos::file &f, unsigned &pos, unsigned rows) {
    unsigned used = 0;
    unsigned col = 0;

    char buf[128];
    unsigned len = 0;
    unsigned at = 0;

    while (used < rows) {
        if (at == len) {
            const int got = f.read(buf, pos, sizeof buf);
            if (got <= 0) break;
            len = static_cast<unsigned>(got);
            at = 0;
        }

        int ch = static_cast<unsigned char>(buf[at++]);
        ++pos;

        if (ch == '\n') { cout << '\n'; ++used; col = 0; continue; }
        if (ch == '\r') continue;
        if (ch == '\t') ch = ' ';
        if (ch < 0x20 || ch > 0x7E) ch = '.';

        cout << static_cast<char>(ch);
        ++col;
        if (col >= 79) { cout << '\n'; ++used; col = 0; }
    }

    if (col && used < rows) { cout << '\n'; ++used; }
}

void page_text(redos::file &f, redos::pipe &kbd) {
    unsigned page_off[text_pages];
    page_off[0] = 0;
    unsigned cur = 0;

    bool redraw = true;
    bool end = false;

    while(1) {
        if (redraw) {
            unsigned pos = page_off[cur];
            print_text(f, pos, text_rows);

            char probe = 0;
            end = f.read(&probe, pos, 1) != 1;

            if (!end && cur + 1 < text_pages) page_off[cur + 1] = pos;
            if (!end && cur + 1 >= text_pages) end = true;

            show_footer(cur + 1, end);
            redraw = false;
        }

        const char key = wait_key(kbd);
        if (key == 'q') return;

        if (key == 'p') {
            if (cur > 0) { --cur; redraw = true; }
        } else if (!end) {
            ++cur;
            redraw = true;
        }
    }
}

void page_hex(redos::file &f, redos::pipe &kbd) {
    char buf[hex_page];
    unsigned cur = 0;

    bool redraw = true;
    bool end = false;

    while(1) {
        if (redraw) {
            const int got = f.read(buf, cur * hex_page, hex_page);
            const unsigned n = got > 0 ? static_cast<unsigned>(got) : 0;

            for (unsigned at = 0; at < n; at += 16) {
                print_hex_line(buf + at, cur * hex_page + at,
                               (n - at > 16) ? 16 : n - at);
            }

            end = n < hex_page;

            show_footer(cur + 1, end);
            redraw = false;
        }

        const char key = wait_key(kbd);
        if (key == 'q') return;

        if (key == 'p') {
            if (cur > 0) { --cur; redraw = true; }
        } else if (!end) {
            ++cur;
            redraw = true;
        }
    }
}

} // namespace

void read_file(redos::file &f, redos::pipe &kbd, bool hex) {
    if (hex) page_hex(f, kbd);
    else page_text(f, kbd);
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

    redos::pipe kbd;
    if (!kbd.open("kbd")) {
        redos::cout << "[read] no kbd\n";
        return 1;
    }

    redos::file f;
    if (!f.open(path)) {
        redos::cout << "[read] open failed: '" << path << "'\n";
        return 1;
    }

    redos::cout << "[read] '" << path << "'  mode=" << (hex ? "hex" : "text") << '\n';

    read_file(f, kbd, hex);

    f.close();
    return 0;
}
