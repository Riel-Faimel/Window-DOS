#pragma GCC optimize("O3")
#include "_mm.hpp"
#include <global/init.hpp>

using namespace mem;

InitPriority(init_order::memory) PhysicalPage physicalpage;
InitPriority(init_order::memory) ImageMemoryManager imagememorymanager;
InitPriority(init_order::memory) MemoryManager memorymanager;
InitPriority(init_order::memory) KernelHeap heap;

bool MemoryManager::grow() {
    constexpr size_t page_size = 4096u;
    constexpr size_t per_page = page_size / sizeof(Allocation);
    static_assert(per_page > 0u);

    for (auto pkg : physicalpage.aloc(PageNum{1}, true)) {
        auto *base = static_cast<u8 *>(static_cast<void *>(pkg.base));
        if (!base) break;

        for (size_t i = 0; i < per_page; ++i) {
            Allocation *record = new (base + i * sizeof(Allocation)) Allocation{};
            record->next_free = free_list;
            free_list = record;
        }
        return true;
    }
    return false;
}

MemoryManager::MemoryManager() {
    using namespace exception;
    try { grow(); } catch (const Memory &e) { throw MemDie{MemDie::NoMem}; }
}

HotFunc void *MemoryManager::alloc(mem::MemSpace space, size_t size, MemAttr attr) {
    using namespace exception;
    if (!size) return nullptr;
    const PageNum pages{static_cast<u64>(static_cast<u64>(size) + 4095u) / 4096u};

    auto al = [&]() -> void * {
        
        if (!free_list && !grow()) throw MemDie{MemDie::NoMem};

        for (auto pkg : physicalpage.aloc(pages, true)) {
            void *image = nullptr;
            if (attr.want) {
                image = reinterpret_cast<void *>(attr.want);
            } else if (attr.paged) {
                // when paging without want addr, alloc from 0x7FF00000
                static u32 vaddr_hint = 0x7FF00000u;
                vaddr_hint -= static_cast<u32>(static_cast<u64>(pages)) * 4096u;
                image = reinterpret_cast<void *>(vaddr_hint);
            } else {
                image = static_cast<void *>(pkg.base);
            }

            if (attr.align &&
                (reinterpret_cast<u32>(image) % attr.align) != 0) {
                physicalpage.dloc(pkg);
                continue;
            }

            ImageMemoryMap mmap{
                pkg.base,
                image,
                ByteNum{pkg.pages},
            };

            MapHandle handle = imagememorymanager.map(space, mmap, attr);
            if (!handle.data) {
                physicalpage.dloc(pkg);
                continue;
            }

            auto *record = free_list;
            free_list = record->next_free;

            record->image = image;
            record->preimage = pkg.base;
            record->pages = pkg.pages;
            record->space = space;
            record->handle = handle;
            record->used = true;
            record->next_used = used_list;
            used_list = record;
            return image;
        }

        throw MemDie{MemDie::NoMem};
    };

    rtl::tryfunction try_zip_once {[](){ heap.zip(); return true; }};
    rtl::tryfunction try_get_once {[](){ return true; }};

    while (true) try {
        return al();
    } catch (const PhyMem &e) {
        switch (e.code) {
        case PhyMem::NoMem:
        case PhyMem::NoContiBlk: {
            if (try_zip_once()) continue;
            throw MemDie{MemDie::NoMem};
        } break;
        case PhyMem::NoNodeSpace: {
            if (try_get_once()) continue;
            throw MemDie{MemDie::NoMem};
        } break;
        default: {
            throw MemDie{MemDie::UnKnownFault};
        } break;
        }
    }
}

HotFunc bool MemoryManager::dlloc(mem::MemSpace space, void *ptr, size_t) {
    if (!ptr) return false;

    // 非空 space 只允许释放该空间的映射：用户态 syscall 不能借一个
    // 猜测的地址释放别的进程（甚至内核）的分配。
    auto *local = space.local();

    auto **link = &used_list;
    while (*link) {
        auto *record = *link;
        if (record->image != ptr ||
            (local && record->space.local() != local)) {
            link = &record->next_used;
            continue;
        }

        *link = record->next_used;

        imagememorymanager.unmap(record->space, record->handle);
        physicalpage.dloc({
            record->preimage,
            record->pages,
        });

        record->used = false;
        record->next_free = free_list;
        free_list = record;
        return true;
    }

    return false;
}
