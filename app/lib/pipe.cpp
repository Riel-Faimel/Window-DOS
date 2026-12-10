#include "pipe.hpp"
#include "syscall.hpp"

namespace redos {

pipe::~pipe() {
    close();
}

bool pipe::open(const char *name) {
    close();

    const unsigned h = redos::open(name);
    if (h == ~0u) return false;

    handle_ = h;
    return true;
}

void pipe::close() {
    if (!handle_) return;

    redos::close(handle_);
    handle_ = 0;
}

bool pipe::valid() const {
    return handle_ != 0;
}

pipe::operator bool () const {
    return valid();
}

unsigned pipe::handle() const {
    return handle_;
}

int pipe::read(void *buf, unsigned count) {
    if (!handle_) return -1;
    return read_block(handle_, buf, count);
}

int pipe::read_plain(void *buf, unsigned count) {
    if (!handle_) return -1;
    return redos::read_plain(handle_, buf, count);
}

pipe &pipe::operator >> (char &c) {
    while (1) {
        const int n = read(&c, 1);
        if (n == 1) return *this;
        if (n < 0 || !handle_) return *this;
    }
}

pipe &pipe::operator >> (unsigned char &c) {
    char t = 0;
    *this >> t;
    c = static_cast<unsigned char>(t);
    return *this;
}

}
