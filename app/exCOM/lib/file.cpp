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

bool file::stat(unsigned &size, unsigned &attr) const {
    if (!handle_) return false;

    // A file's list() contains its own entry first; the kernel writes the
    // full path as that entry's name.  512 is enough for a FAT path plus the
    // fixed record header and keeps this off the small user stack.
    alignas(4) unsigned char buf[512];
    const int total = cluster_list(handle_, buf, sizeof buf);
    if (total <= 0) return false;

    const auto *e = reinterpret_cast<const cluster_entry *>(buf);
    if (e->name_len > sizeof buf) return false;
    const unsigned rec = static_cast<unsigned>(sizeof(cluster_entry)) +
                         ((e->name_len + 3u) & ~3u);
    if (rec > sizeof buf) return false;

    size = e->size;
    attr = e->attr;
    return true;
}

}
