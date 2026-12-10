#include "syscall.hpp"
#include "out.hpp"

namespace redos {

bool trace_syscalls = false;

unsigned syscall(unsigned number, unsigned arg0, unsigned arg1, unsigned arg2,
                 unsigned arg3, bool *error) {
    unsigned ret = 0;
    unsigned char carry = 0;

    asm volatile (
        "int $0x2f\n"
        "setc %1\n"
        : "=a"(ret), "=r"(carry)
        : "a"(number), "b"(arg0), "c"(arg1), "d"(arg2), "S"(arg3)
        : "cc", "memory"
    );

    if (error) *error = carry != 0;
    return ret;
}

void print(const char *s) {
    syscall(sys_print, reinterpret_cast<unsigned>(s));
}

void putchar(char c) {
    char text[2] = { c, '\0' };
    print(text);
}

unsigned open(const char *name) {
    bool err = false;
    const unsigned h = syscall(
        sys_stream_open, reinterpret_cast<unsigned>(name), 0, 0, 0, &err);
    return err ? ~0u : h;
}

void close(unsigned handle) {
    syscall(sys_stream_close, handle);
}

int read_block(unsigned handle, void *buf, unsigned n) {
    bool err = false;
    const unsigned got = syscall(
        sys_stream_read_block, handle, reinterpret_cast<unsigned>(buf), n, 0, &err);
    return err ? -1 : static_cast<int>(got);
}

int read_plain(unsigned handle, void *buf, unsigned n) {
    bool err = false;
    const unsigned got = syscall(
        sys_stream_read_plain, handle, reinterpret_cast<unsigned>(buf), n, 0, &err);
    return err ? -1 : static_cast<int>(got);
}

unsigned cluster_open(const char *path) {
    if (trace_syscalls) cout << "[sc] open '" << path << "'\n";
    bool err = false;
    const unsigned h = syscall(
        sys_cluster_open, reinterpret_cast<unsigned>(path), 0, 0, 0, &err);
    if (trace_syscalls) cout << "[sc] open -> " << h << (err ? " ERR" : "") << '\n';
    return err ? ~0u : h;
}

void cluster_close(unsigned handle) {
    if (trace_syscalls) cout << "[sc] close h=" << handle << '\n';
    syscall(sys_cluster_close, handle);
}

int cluster_read(unsigned handle, void *buf, unsigned byte_offset, unsigned count) {
    if (trace_syscalls)
        cout << "[sc] read h=" << handle << " off=" << byte_offset
             << " n=" << count << '\n';
    bool err = false;
    const unsigned got = syscall(
        sys_cluster_read, handle, reinterpret_cast<unsigned>(buf), byte_offset, count, &err);
    if (trace_syscalls)
        cout << "[sc] read -> " << (err ? -1 : static_cast<int>(got)) << '\n';
    return err ? -1 : static_cast<int>(got);
}

int cluster_write(unsigned handle, const void *buf, unsigned byte_offset, unsigned count) {
    if (trace_syscalls)
        cout << "[sc] write h=" << handle << " off=" << byte_offset
             << " n=" << count << '\n';
    bool err = false;
    const unsigned put = syscall(
        sys_cluster_write, handle, reinterpret_cast<unsigned>(buf), byte_offset, count, &err);
    if (trace_syscalls)
        cout << "[sc] write -> " << (err ? -1 : static_cast<int>(put)) << '\n';
    return err ? -1 : static_cast<int>(put);
}

int cluster_list(unsigned handle, void *out, unsigned bytes) {
    if (trace_syscalls)
        cout << "[sc] list h=" << handle << " bytes=" << bytes << '\n';
    bool err = false;
    const unsigned n = syscall(
        sys_cluster_list, handle, reinterpret_cast<unsigned>(out), bytes, 0, &err);
    if (trace_syscalls)
        cout << "[sc] list -> " << (err ? -1 : static_cast<int>(n)) << '\n';
    return err ? -1 : static_cast<int>(n);
}

int cluster_create(const char *path, unsigned attr) {
    if (trace_syscalls)
        cout << "[sc] create '" << path << "' attr=" << attr << '\n';
    bool err = false;
    const unsigned re = syscall(
        sys_cluster_create, reinterpret_cast<unsigned>(path), attr, 0, 0, &err);
    if (trace_syscalls)
        cout << "[sc] create -> " << (err ? -1 : static_cast<int>(re)) << '\n';
    return err ? -1 : static_cast<int>(re);
}

int cluster_delete(const char *path) {
    if (trace_syscalls) cout << "[sc] delete '" << path << "'\n";
    bool err = false;
    const unsigned re = syscall(
        sys_cluster_delete, reinterpret_cast<unsigned>(path), 0, 0, 0, &err);
    if (trace_syscalls)
        cout << "[sc] delete -> " << (err ? -1 : static_cast<int>(re)) << '\n';
    return err ? -1 : static_cast<int>(re);
}

void *alloc(unsigned bytes) {
    bool err = false;
    const unsigned p = syscall(sys_alloc, bytes, 0, 0, 0, &err);
    return err ? nullptr : reinterpret_cast<void *>(p);
}

void free(void *ptr) {
    syscall(sys_free, reinterpret_cast<unsigned>(ptr));
}

unsigned screen_open(const char *name) {
    bool err = false;
    const unsigned h = syscall(
        sys_screen_open, reinterpret_cast<unsigned>(name), 0, 0, 0, &err);
    return err ? 0u : h;
}

unsigned screen_info(unsigned handle) {
    bool err = false;
    const unsigned info = syscall(sys_screen_info, handle, 0, 0, 0, &err);
    return err ? 0u : info;
}

int screen_flush(unsigned handle, const void *pixels,
                 unsigned x, unsigned y, unsigned w, unsigned h) {
    bool err = false;
    const unsigned xy = (x << 16) | (y & 0xFFFFu);
    const unsigned wh = (w << 16) | (h & 0xFFFFu);
    const unsigned re = syscall(
        sys_screen_flush, handle, reinterpret_cast<unsigned>(pixels), xy, wh, &err);
    return err ? -1 : static_cast<int>(re);
}

void screen_wait(unsigned handle) {
    syscall(sys_screen_wait, handle);
}

void screen_close(unsigned handle) {
    syscall(sys_screen_close, handle);
}

int exec(const char *path, unsigned argc, const void *argv) {
    bool err = false;
    const unsigned re = syscall(
        sys_exec, reinterpret_cast<unsigned>(path), argc,
        reinterpret_cast<unsigned>(argv), 0, &err);
    return err ? -1 : static_cast<int>(re);
}

void wait() {
    syscall(sys_wait);
}

void exit() {
    asm volatile ("int $0x20" ::: "memory");
    __builtin_unreachable();
}

}
