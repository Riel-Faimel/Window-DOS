#include "out.hpp"
#include "syscall.hpp"

namespace redos {

namespace {

void write_number(unsigned value, unsigned base, unsigned digits) {
    static const char table[] = "0123456789ABCDEF";
    char tmp[32];
    unsigned n = 0;

    if (value == 0 && digits == 0) {
        putchar('0');
        return;
    }

    while (value) {
        tmp[n++] = table[value % base];
        value /= base;
    }
    while (n < digits) tmp[n++] = '0';
    while (n) putchar(tmp[--n]);
}

} // namespace

out &out::operator << (const char *s) {
    print(s);
    return *this;
}

out &out::operator << (char c) {
    putchar(c);
    return *this;
}

out &out::operator << (unsigned v) {
    write_number(v, 10, 0);
    return *this;
}

out &out::operator << (int v) {
    if (v < 0) {
        putchar('-');
        write_number(0u - static_cast<unsigned>(v), 10, 0);
    } else {
        write_number(static_cast<unsigned>(v), 10, 0);
    }
    return *this;
}

out &out::operator << (hex h) {
    write_number(h.value, 16, h.digits);
    return *this;
}

out &out::operator << (const void *p) {
    write_number(reinterpret_cast<unsigned>(p), 16, 8);
    return *this;
}

out cout;

}
