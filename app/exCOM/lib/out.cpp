#include "out.hpp"
#include "syscall.hpp"
#include "text.hpp"

namespace redos {

void out::push(char c) {
    if (c == '\0') return;

    // 留一个字节给结尾的 '\0'。
    if (used + 1 >= buffer_size) flush();

    buffer[used++] = c;

    // 一行一提交：既保证交互输出及时，又避免每个字符一次 syscall。
    if (c == '\n') flush();
}

void out::flush() {
    if (!used) return;

    buffer[used] = '\0';

    if (text_backend) {
        text_backend->write(buffer, used);
    } else {
        print(buffer);
    }

    used = 0;
}

void out::set_text(text *t) {
    flush();
    text_backend = t;
}

void out::number(unsigned value, unsigned base, unsigned digits) {
    static const char table[] = "0123456789ABCDEF";
    char tmp[32];
    unsigned n = 0;

    if (value == 0 && digits == 0) {
        push('0');
        return;
    }

    while (value) {
        tmp[n++] = table[value % base];
        value /= base;
    }
    while (n < digits) tmp[n++] = '0';
    while (n) push(tmp[--n]);
}

out::~out() {
    flush();
}

out &out::operator << (const char *s) {
    if (!s) return *this;

    while (*s) push(*s++);
    return *this;
}

out &out::operator << (char c) {
    push(c);
    return *this;
}

out &out::operator << (unsigned v) {
    number(v, 10, 0);
    return *this;
}

out &out::operator << (int v) {
    if (v < 0) {
        push('-');
        number(0u - static_cast<unsigned>(v), 10, 0);
    } else {
        number(static_cast<unsigned>(v), 10, 0);
    }
    return *this;
}

out &out::operator << (hex h) {
    number(h.value, 16, h.digits);
    return *this;
}

out &out::operator << (const void *p) {
    number(reinterpret_cast<unsigned>(p), 16, 8);
    return *this;
}

out cout;

}
