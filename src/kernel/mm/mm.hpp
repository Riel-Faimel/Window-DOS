#ifndef __kernel_mm_mm
#define __kernel_mm_mm

#include <global/type.hpp>
#include <global/memory.hpp>
#include <interface/mem/img_mem.hpp>

class MemoryManager {
    struct Allocation {
        void *image = nullptr;
        mem::Address preimage{0u};
        mem::PageNum pages{};
        mem::MemSpace space{};
        mem::MapHandle handle{};

        Allocation *next_free = nullptr;
        Allocation *next_used = nullptr;
        bool used = false;
    };

    Allocation *free_list = nullptr;
    Allocation *used_list = nullptr;

    bool grow();

public:
    MemoryManager();
    void *alloc(mem::MemSpace, size_t, mem::MemAttr);
    bool dlloc(mem::MemSpace, void *, size_t);
};

extern MemoryManager memorymanager;

#endif
