#include "start.hpp"
#include "screen.hpp"
#include "pipe.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;

    redos::screen scr;
    if (!scr.open()) {
        cout << "[game] screen open failed\n";
        return 1;
    }

    redos::pipe mouse;
    if (!mouse.open("mouse")) {
        scr.close();
        cout << "[game] mouse open failed\n";
        return 1;
    }

    redos::pipe kbd;
    if (!kbd.open("kbd")) {
        mouse.close();
        scr.close();
        cout << "[game] kbd open failed\n";
        return 1;
    }

    int cx = static_cast<int>(scr.width() / 2);
    int cy = static_cast<int>(scr.height() / 2);
    bool left = false;

    while (1) {
        unsigned char event[3];
        while (mouse.read_plain(event, sizeof event) == 3) {
            left = (event[0] & 0x01) != 0;
            cx += static_cast<signed char>(event[1]);
            cy += static_cast<signed char>(event[2]);
        }

        if (cx < 0) cx = 0;
        if (cy < 0) cy = 0;
        if (cx >= static_cast<int>(scr.width())) cx = static_cast<int>(scr.width()) - 1;
        if (cy >= static_cast<int>(scr.height())) cy = static_cast<int>(scr.height()) - 1;

        char key = 0;
        bool quit = false;
        while (kbd.read_plain(&key, 1) > 0) {
            if (key == 'q') quit = true;
        }
        if (quit) break;

        scr.clear(redos::blue);

        const unsigned frame = left ? redos::yellow : redos::white;
        scr.frame_rect(static_cast<unsigned>(cx - 12 < 0 ? 0 : cx - 12),
                       static_cast<unsigned>(cy - 12 < 0 ? 0 : cy - 12),
                       24, 24, frame);

        scr.line(cx - 20, cy, cx + 20, cy, redos::red);
        scr.line(cx, cy - 20, cx, cy + 20, redos::red);

        if (!scr.flush()) break;
        scr.wait();
    }

    kbd.close();
    mouse.close();
    scr.close();
    cout << "[game] done\n";
    return 0;
}
