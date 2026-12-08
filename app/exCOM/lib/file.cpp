#include "file.hpp"
#include "syscall.hpp"

namespace redos {

file::~file() {
    close();
}

bool file::open(const char *path) {
    close();

    const unsigned h = redos::cluster_open(path);
    if (h == ~0u) return false;

    handle_ = h;
    return true;
}

void file::close() {
    if (!handle_) return;

    redos::cluster_close(handle_);
    handle_ = 0;
}

bool file::valid() const {
    return handle_ != 0;
}

file::operator bool () const {
    return valid();
}

unsigned file::handle() const {
    return handle_;
}

int file::read(void *buf, unsigned byte_offset, unsigned count) const {
    if (!handle_) return -1;
    return cluster_read(handle_, buf, byte_offset, count);
}

int file::operator [] (unsigned index) const {
    unsigned char c = 0;
    if (read(&c, index, 1) != 1) return -1;
    return c;
}

int file::write(const void *buf, unsigned byte_offset, unsigned count) const {
    if (!handle_) return -1;
    return cluster_write(handle_, buf, byte_offset, count);
}

int file::list(void *buf, unsigned bytes) const {
    if (!handle_) return -1;
    return cluster_list(handle_, buf, bytes);
}

}
