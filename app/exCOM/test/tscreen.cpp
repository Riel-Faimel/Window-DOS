#include "start.hpp"
#include "screen.hpp"
#include "pipe.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;

    redos::screen scr;
    if (!scr.open()) {
        cout << "[tscreen] open failed\n";
        return 1;
    }

    redos::pipe kbd;
    if (!kbd.open("kbd")) {
        cout << "[tscreen] kbd failed\n";
        scr.close();
        return 1;
    }

    cout << "[tscreen] " << scr.width() << 'x' << scr.height() << "\n";

    unsigned x = 0;
    unsigned y = 200;

    for (unsigned frame = 0; frame < 100000; ++frame) {
        scr.clear(redos::blue);
        scr.rect(x, y, 80, 60, redos::yellow);
        scr.rect(0, 0, scr.width(), 16, redos::dark_gray);

        scr.frame_rect(8, 96, 200, 120, redos::white);
        scr.line(100, 300, 500, 400, redos::red);
        scr.circle(320, 240, 60, redos::green);

        if (!scr.flush()) {
            cout << "[tscreen] flush failed\n";
            break;
        }

        scr.wait();

        char c = 0;
        while (kbd.read_plain(&c, 1) > 0) {
            if (c == 'q') {
                frame = 100000;
                break;
            }
        }

        x += 4;
        if (x + 80 >= scr.width()) x = 0;
    }

    scr.close();
    cout << "[tscreen] done\n";
    return 0;
}
