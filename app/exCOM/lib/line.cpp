#include "line.hpp"
#include "out.hpp"

namespace redos {

void read_line(pipe &kbd, char *buf, unsigned cap) {
    unsigned len = 0;

    while (1) {
        char c = 0;
        kbd >> c;

        if (c == '\r') continue;
        if (c == '\n') {
            cout << '\n';
            break;
        }
        if (c == '\b') {
            if (len) {
                --len;
                cout << '\b';
            }
            continue;
        }
        if (len + 1 < cap) {
            buf[len++] = c;
            cout << c;
        }
    }

    buf[len] = '\0';
}

}
