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

extern "C" [[noreturn]] 
__attribute__((optimize("O3"))) void RuntimeMain() {
    for (char *c = __bss_start; c != __bss_end; ++c) {
        *c = 0;
    }

    for (Ctor *ctor = __CTOR_LIST__ + 1; ctor != __CTOR_END__; ++ctor) {
        if (!*ctor) break;
        (*ctor)();
    }

    KernelHeap global_heap;
    ExceptionPool exception_pool{};

    LoaderMain();
}
