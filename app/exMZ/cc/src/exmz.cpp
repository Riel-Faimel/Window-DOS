#include "exmz.hpp"
#include "file.hpp"
#include "syscall.hpp"

namespace cc {

namespace {

constexpr unsigned image_base = 0x400000;
constexpr unsigned header_size = 0x40;
constexpr unsigned max_memory = 64u * 1024u * 1024u;

void put32(unsigned char* p, unsigned value) {
    p[0] = static_cast<unsigned char>(value);
    p[1] = static_cast<unsigned char>(value >> 8);
    p[2] = static_cast<unsigned char>(value >> 16);
    p[3] = static_cast<unsigned char>(value >> 24);
}

unsigned file_size(const char* path) {
    redos::file f;
    if (!f.open(path)) return ~0u;

    char buf[256];
    const int total = f.list(buf, sizeof buf);
    f.close();
    if (total <= 0) return ~0u;

    return reinterpret_cast<const redos::cluster_entry*>(buf)->size;
}

}

void ExmzImage::build_header(unsigned char header[64], unsigned image_size,
                             unsigned bss_size) {
    for (unsigned i = 0; i < 64; ++i) header[i] = 0;

    header[0] = 'E'; header[1] = 'X'; header[2] = 'M'; header[3] = 'Z';

    put32(header + 4, header_size);
    put32(header + 8, header_size + image_size);
    put32(header + 12, image_size);
    put32(header + 16, image_size + bss_size);
    put32(header + 20, image_base);
    put32(header + 24, 0);
    put32(header + 28, 0);
    put32(header + 32, 0);
    put32(header + 36, 0);
    put32(header + 40, 0);
    put32(header + 44, 0);
}

bool ExmzImage::write(const char* path, const unsigned char* image,
                      unsigned image_size, unsigned bss_size,
                      Diagnostics& diag) {
    const unsigned memory_size = image_size + bss_size;

    if (image_size == 0 || memory_size < image_size || memory_size > max_memory) {
        diag.error("image size out of range");
        return false;
    }

    unsigned char header[64];
    build_header(header, image_size, bss_size);

    redos::cluster_delete(path);
    if (redos::cluster_create(path, 0) != 0) {
        diag.error("cannot create output file");
        return false;
    }

    redos::file f;
    if (!f.open(path)) {
        diag.error("cannot open output file");
        return false;
    }

    if (f.write(header, 0, sizeof header) != static_cast<int>(sizeof header) ||
        f.write(image, sizeof header, image_size) != static_cast<int>(image_size)) {
        f.close();
        diag.error("short write on output file");
        return false;
    }
    f.close();

    if (file_size(path) != header_size + image_size) {
        diag.error("output size mismatch");
        return false;
    }

    return true;
}

}
