#include "line.hpp"
#include "out.hpp"

namespace redos {

void read_line(pipe &kbd, char *buf, unsigned cap) {
    unsigned len = 0;

    // 调用者通常先 cout << "> " 再进来；把提示符提交出去再等键盘。
    cout.flush();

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
                cout.flush();
            }
            continue;
        }
        if (len + 1 < cap) {
            buf[len++] = c;
            cout << c;
            cout.flush();
        }
    }

    buf[len] = '\0';
}

}
