#include "hexdump.hpp"
#include "out.hpp"

namespace redos {

void print_hex_line(const char *p, unsigned base, unsigned len) {
    cout << hex{base, 4} << ": ";

    for (unsigned i = 0; i < 16; ++i) {
        if (i < len) {
            cout << hex{static_cast<unsigned char>(p[i]), 2} << ' ';
        } else {
            cout << "   ";
        }
    }

    cout << " |";

    for (unsigned i = 0; i < len; ++i) {
        const char c = p[i];
        cout << static_cast<char>((c >= 0x20 && c < 0x7F) ? c : '.');
    }

    cout << "|\n";
}

}
