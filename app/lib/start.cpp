#include "start.hpp"

using global_constructor = void (*)();
using global_destructor = void (*)();

extern "C" {
    extern global_constructor __init_array_start[];
    extern global_constructor __init_array_end[];
    extern global_destructor __fini_array_start[];
    extern global_destructor __fini_array_end[];
}

void *__dso_handle __asm__("__dso_handle")
    __attribute__((visibility("hidden"))) = &__dso_handle;

extern "C" int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }

/* -fno-use-cxa-atexit makes static locals register through atexit. */
extern "C" int atexit(void (*)()) { return 0; }

extern "C" __attribute__((used, section(".text"))) void _start() {
    unsigned argc;
    char **argv;
    asm volatile ("" : "=a"(argc), "=d"(argv));

    for (auto ctor = __init_array_start; ctor != __init_array_end; ++ctor) {
        (*ctor)();
    }

    main(argc, argv);

    for (auto dtor = __fini_array_start; dtor != __fini_array_end; ++dtor) {
        (*dtor)();
    }

    asm volatile ("int $0x20" ::: "memory");
}
