#include "start.hpp"
#include "syscall.hpp"
#include "pipe.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;
    using redos::hex;

    cout << "[t] kbd begin\n";

    redos::pipe kbd;
    if (!kbd.open("kbd")) {
        cout << "[t] open kbd FAILED\n";
        redos::exit();
    }

    cout << "[t] type keys, q quits\n";

    while (1) {
        char c = 0;
        const int n = kbd.read(&c, 1);

        if (n < 0) {
            cout << "[t] read error\n";
            break;
        }
        if (n == 0) {
            cout << "[t] read 0\n";
            continue;
        }

        cout << "[t] got '" << c << "' " << hex{static_cast<unsigned char>(c), 2} << '\n';

        if (c == 'q') break;
    }

    cout << "[t] kbd end\n";
    redos::exit();
}
