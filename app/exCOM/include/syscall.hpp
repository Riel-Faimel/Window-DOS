#ifndef __app_include_syscall_hpp
#define __app_include_syscall_hpp

namespace redos {

/** Set by a diagnostic app (asm) to trace cluster syscalls. */
extern bool trace_syscalls;

/** 与 kernel 的 interface/syscall/re.hpp 编号一致。 */
enum syscall_id : unsigned {
    sys_print = 0x01,
    sys_run_thread,
    sys_stream_open,
    sys_stream_read_block,
    sys_cluster_open,
    sys_cluster_read,
    sys_stream_close,
    sys_cluster_close,
    sys_cluster_write,
    sys_cluster_list,
    sys_cluster_create,
    sys_cluster_delete,
    sys_exec,
    sys_wait,
    sys_stream_read_int,
    sys_stream_read_plain,
    sys_alloc,
    sys_free,
    sys_screen_open,
    sys_screen_info,
    sys_screen_flush,
    sys_screen_close,
    sys_screen_wait,
};

/** cluster_list 返回的记录：{ size, attr, name_len, name[] }，按 4 字节对齐。 */
struct cluster_entry {
    unsigned size;
    unsigned attr;
    unsigned name_len;
    char name[];

    char operator [] (unsigned i) const {
        if (i >= name_len) return '\0';
        return name[i];
    }

    const cluster_entry *next() const {
        return reinterpret_cast<const cluster_entry *>(
            reinterpret_cast<const char *>(this) + sizeof(cluster_entry) + ((name_len + 3u) & ~3u));
    }
};

constexpr unsigned attr_read_only = 0x01;
constexpr unsigned attr_hidden    = 0x02;
constexpr unsigned attr_system    = 0x04;
constexpr unsigned attr_directory = 0x10;

/**
 * 裸系统调用：eax = number，ebx/ecx/edx/esi = arg0..arg3，
 * 返回值在 eax，CF 置位表示失败（error 非空时回填）。
 */
unsigned syscall(unsigned number, unsigned arg0 = 0, unsigned arg1 = 0,
                 unsigned arg2 = 0, unsigned arg3 = 0, bool *error = nullptr);

void putchar(char c);
void print(const char *s);

/** Stream / IntStream。block 是阻塞读；plain 是拉式非阻塞读。 */
unsigned open(const char *name);
void close(unsigned handle);
int read_block(unsigned handle, void *buf, unsigned n);
int read_plain(unsigned handle, void *buf, unsigned n);

/** Cluster 服务。offset/count 的顺序与内核 DLS::read/write 一致。 */
unsigned cluster_open(const char *path);
void cluster_close(unsigned handle);
int cluster_read(unsigned handle, void *buf, unsigned byte_offset, unsigned count);
int cluster_write(unsigned handle, const void *buf, unsigned byte_offset, unsigned count);
int cluster_list(unsigned handle, void *out, unsigned bytes);
int cluster_create(const char *path, unsigned attr = 0);
int cluster_delete(const char *path);

/**
 * 内存。alloc 按页映射到当前进程空间，返回页对齐地址；失败返回 nullptr。
 * free 只接受本进程 alloc 返回的指针。
 */
void *alloc(unsigned bytes);
void free(void *ptr);

/** 图形窗口。info 返回 (width << 16) | height。 */
unsigned screen_open(const char *name);
unsigned screen_info(unsigned handle);
int screen_flush(unsigned handle, const void *pixels,
                 unsigned x, unsigned y, unsigned w, unsigned h);
void screen_wait(unsigned handle);
void screen_close(unsigned handle);

/** 进程。 */
int exec(const char *path, unsigned argc = 0, const void *argv = nullptr);
void wait();
[[noreturn]] void exit();

}

#endif
