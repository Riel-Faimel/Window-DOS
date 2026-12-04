#include <global/type.hpp>
#include <mm/krnlheap.hpp>
#include "../cppstdlib/eh_frame.hpp"
#include <global/macro.hpp>

extern "C" {

[[noreturn]] void LoaderMain();
typedef void (*Ctor)();
extern Ctor __CTOR_LIST__[];
extern Ctor __CTOR_END__[];
extern char __bss_start[];
extern char __bss_end[];

void *__dso_handle = &__dso_handle;
int __cxa_atexit(void (*) (void *), void *, void *) { return 0; }

}

namespace {

// 诊断用：数内核被“重新进入”了几次。
// 初值非零 -> 落在 .data；RuntimeMain 只清 .bss，也没有任何东西会重置 .data：
//   * 重新跳回 _start（内存镜像没被重载）-> 会累加：boot#01 -> boot#02 -> ...
//   * 整机复位 / 引导器重新加载内核 -> 被镜像初值覆盖，永远停在 boot#01
volatile unsigned boot_mark = 0x40000000u;

// 直接写文本显存：不依赖 kout、也不依赖任何 ctor。
void show_boot_mark() {
    boot_mark = boot_mark + 1;
    const unsigned v = boot_mark & 0xFFu;
    static const char hex[] = "0123456789ABCDEF";
    volatile unsigned char *vga =
        reinterpret_cast<volatile unsigned char *>(0xB8000);
    // 第 24 行（屏幕最底下）开头：boot#NN，避开正常输出
    const int base = (24 * 80) * 2;
    const char *tag = "boot#";
    for (int i = 0; i < 5; ++i)
        vga[base + i * 2] = static_cast<unsigned char>(tag[i]);
    vga[base + 5 * 2] = static_cast<unsigned char>(hex[(v >> 4) & 0xF]);
    vga[base + 6 * 2] = static_cast<unsigned char>(hex[v & 0xF]);
}

} // namespace

extern "C" [[noreturn]] 
__attribute__((optimize("O3"))) void RuntimeMain() {
    for (char *c = __bss_start; c != __bss_end; ++c) { *c = 0; }
    for (Ctor *ctor = __CTOR_LIST__ + 1; ctor != __CTOR_END__; ++ctor) {
        if (!*ctor) break;
        (*ctor)();
    }
    // 必须放在 ctor 之后：屏幕后端初始化时会清屏，放前面会被擦掉。
    show_boot_mark();
    ExceptionPool exception_pool{};
    LoaderMain();
}
