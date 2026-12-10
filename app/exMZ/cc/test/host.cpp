// Host-side harness: runs cc's front/back end on the build machine so the
// parser and exMZ writer can be tested without booting renew-DOS.
// Build:
//   g++ -std=c++20 -I src -I ../../include -Dmain=cc_main
//       src/*.cpp test/host.cpp -o test/cc_host.exe

#undef main

#include <cstdio>
#include <cstring>

#include "file.hpp"
#include "out.hpp"
#include "syscall.hpp"

namespace redos {

static FILE* files[16] = {};

out cout;

void out::push(char c) {
    std::fputc(c, stdout);
}

void out::flush() {
    std::fflush(stdout);
}

void out::set_text(text*) {}

out::~out() {}

out& out::operator<<(const char* s) {
    for (; s && *s; ++s) push(*s);
    return *this;
}

out& out::operator<<(char c) { push(c); return *this; }

out& out::operator<<(unsigned v) { std::printf("%u", v); return *this; }

out& out::operator<<(int v) { std::printf("%d", v); return *this; }

out& out::operator<<(hex h) { std::printf("%0*X", h.digits ? int(h.digits) : 1, h.value); return *this; }

out& out::operator<<(const void* p) {
    std::printf("%08X", unsigned(reinterpret_cast<size_t>(p)));
    return *this;
}

file::~file() { close(); }

bool file::open(const char* path) {
    close();
    for (unsigned i = 0; i < 16; ++i) {
        if (!files[i]) {
            files[i] = std::fopen(path, "r+b");
            if (!files[i]) return false;
            handle_ = i + 1;
            return true;
        }
    }
    return false;
}

void file::close() {
    if (!handle_) return;
    std::fclose(files[handle_ - 1]);
    files[handle_ - 1] = nullptr;
    handle_ = 0;
}

bool file::valid() const { return handle_ != 0; }

file::operator bool() const { return valid(); }

unsigned file::handle() const { return handle_; }

int file::read(void* buf, unsigned offset, unsigned count) const {
    FILE* f = files[handle_ - 1];
    if (!f) return -1;
    std::fseek(f, long(offset), SEEK_SET);
    const int got = int(std::fread(buf, 1, count, f));
    return got;
}

int file::write(const void* buf, unsigned offset, unsigned count) const {
    FILE* f = files[handle_ - 1];
    if (!f) return -1;
    std::fseek(f, long(offset), SEEK_SET);
    const int put = int(std::fwrite(buf, 1, count, f));
    std::fflush(f);
    return put;
}

int file::list(void* buf, unsigned bytes) const {
    FILE* f = files[handle_ - 1];
    if (!f) return -1;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);

    if (bytes < sizeof(cluster_entry) + 4) return -1;
    auto* entry = reinterpret_cast<cluster_entry*>(buf);
    entry->size = unsigned(size);
    entry->attr = 0;
    entry->name_len = 1;
    entry->name[0] = 'X';
    return 1;
}

int file::operator[](unsigned) const { return -1; }

int cluster_create(const char* path, unsigned) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return -1;
    std::fclose(f);
    return 0;
}

int cluster_delete(const char* path) {
    return std::remove(path) == 0 ? 0 : -1;
}

}

int cc_main(unsigned argc, char** argv);

int main(int argc, char** argv) {
    if (argc < 2) return cc_main(0, argv);
    return cc_main(unsigned(argc - 1), argv + 1);
}
