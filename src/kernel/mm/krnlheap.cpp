#pragma GCC optimize("O3")
#include "_krnlheap.hpp"

using namespace mem;

KernelHeap::KernelHeap(): KernelHeapFormat{} {}

KernelHeapFormat::KernelHeapFormat(){
    auto pkg = memorymanager.alloc({}, 4096u*4096u, {.ring = 0});
    format(pkg);
}
KernelHeapFormat::SubZone *KernelHeapFormat::createzone(u32 level) {
    u32 size_need = static_cast<u32>(slot_size(level));

    for (auto &page : rtl::list_tranveser{sb->page_head})
    if (page.get_free_size() > size_need) // page large enough
    for (auto &subzone : page.subzone_tranveser())
    if (subzone.is_free_dc()) {// free subzone
        for (auto &nz : page.subzone_tranveser((SubZone *)(subzone.end))) {
            if(!nz.is_free_dc()) break;
            // merge
            subzone.end = nz.end;
            nz.end = 0;
            nz.objsize = 0;
            nz.type = SubZone::Type::nul;
        }
        u32 available = (u32)subzone.end - (u32)(&subzone+1);
        if (available >= size_need + (u32)sizeof(SubZone)) { // room for objects + terminator
            if (page.create_subzone(&subzone, size_need)) {
                format_subzone(&subzone, level);
                return &subzone;
            }
        }
    }
    // not found
    PageNum pages{512u};
    void *base = memorymanager.alloc({}, 512u * 4096u, {.ring = 0});
    if (!base) {
        pages = PageNum{2u};
        base = memorymanager.alloc({}, 2u * 4096u, {.ring = 0});
    }
    if (!base) return nullptr;
    auto page = include(PagePackage{Address{base}, pages});
    for (auto &subzone : page->subzone_tranveser()) {
        if (page->create_subzone(&subzone, size_need)) {
            format_subzone(&subzone, level);
            return &subzone;
        }
    }
    return nullptr;
}
bool KernelHeapFormat::PageHead::create_subzone(SubZone *free_sz, size_t size) {
    void *old_end = free_sz->end;
    size_t available = (u8 *)old_end - (u8 *)(free_sz + 1);
    size_t count = available / size;
    if (count > 0x40) count = 0x40;
    // Leave room for the trailing SubZone descriptor.
    while (count && count * size + sizeof(SubZone) > available) --count;
    if (count == 0) return false;

    free_sz->objsize = (u16)size;
    free_sz->end = (u8 *)(free_sz + 1) + size * count;
    free_sz->type = SubZone::Type::inl;

    // free subzone
    new (free_sz->end) SubZone {
        .end = old_end,
    };
    return true;
}
void KernelHeapFormat::deletezone(KernelHeapFormat::SubZone *zone) {
    zone->objsize = 0; // label of free
}
void KernelHeapFormat::format_subzone(SubZone *sz, u32 level) {
    ObjHeader buf{}, *lastptr = &buf;
    BoxNum objcount = 0;
    for(
        u8 *objptr = (u8 *)(sz+1);objptr < sz->end;
        lastptr = (ObjHeader *)objptr, objptr+=sz->objsize
    ) {
        ((ObjHeader *)objptr)->head_guard = 0;
        lastptr->next = (ObjHeader *)objptr;
        objcount++;
    }
    lastptr->next = sb->free_zones[level].obj_start;
    sb->free_zones[level].obj_start = buf.next;
    sb->free_zones[level].free_count += objcount;
    //kout << "level(C): " << level << ", start: " << sb->free_zones[level].obj_start << '\n';
}
void KernelHeapFormat::format(void *base) {
    constexpr PageNum pages{4096u};
    const Address baseaddr{base};

    sb = (SuperBlock *)new (Pointer<ObjHeader>{baseaddr}) SuperBlock {
        .magic = SuperBlockMagic, .total_pages = pages
    };
    sb->page_head = (PageHead *) new (sb+1) PageHead {
        Pointer<int>(baseaddr + static_cast<ByteNum>(pages))
    };
}
KernelHeapFormat::PageHead *KernelHeapFormat::include(PagePackage addrpkg) {
    PageHead *page = new (static_cast<void *>(Pointer<int>{addrpkg.base})) PageHead {
        (void *)(Pointer<int>{addrpkg.base+static_cast<ByteNum>(addrpkg.pages)})
    };
    page->next = sb->page_head;
    sb->page_head = page;
    return page;
}

// === tools ===
bool KernelHeapFormat::SubZone::is_end_dc() {
    return type == Type::end;
}
bool KernelHeapFormat::SubZone::is_free_dc() {
    return objsize == 0;
}
KernelHeapFormat::PageHead::PageHead(void *endaddr):
magic{PageHeadMagic}, page_end{endaddr} {
    auto subzone_baseptr = (SubZone *)(this+1);
    new (subzone_baseptr) SubZone { .end = endaddr, };
}
u32 KernelHeapFormat::PageHead::get_free_size() {
    u32 size = 0;
    for (auto subzone : subzone_tranveser())
    if (subzone.is_free_dc())
    size += ((u8 *)subzone.end - (u8 *)(&subzone+1));

    return size;
}
KernelHeapFormat::PageHead::tran::iterator &
KernelHeapFormat::PageHead::tran::iterator::operator++() {
    if (!ptr) return *this;
    if (ptr->is_end_dc()) ptr = nullptr;
    else ptr = static_cast<SubZone *>(ptr->end);
    return *this;
}
KernelHeapFormat::PageHead *KernelHeapFormat::search_page(void *obj) {
    for (auto &page : rtl::list_tranveser{sb->page_head})
    if (obj > (void *)&page && obj < page.page_end) return &page;
    return nullptr;
}
KernelHeapFormat::SubZone *KernelHeapFormat::search_zone(void *obj, KernelHeapFormat::PageHead *page) {
    for (auto &subzone : page->subzone_tranveser())
    if (obj > &subzone+1 && obj < subzone.end) return &subzone;
    return nullptr;
}
bool KernelHeapFormat::page_is_empty(PageHead *page) {
    for (auto &subzone : page->subzone_tranveser()) {
        if (subzone.is_end_dc()) continue;
        if (!subzone.objsize || !subzone.end) continue;

        for (auto *obj = reinterpret_cast<ObjHeader *>(&subzone + 1);
             reinterpret_cast<u8 *>(obj) < reinterpret_cast<u8 *>(subzone.end);
             obj = reinterpret_cast<ObjHeader *>(
                 reinterpret_cast<u8 *>(obj) + subzone.objsize
             )) {
            if (obj->head_guard == ObjectHeadGuard) return false;
        }
    }
    return true;
}
void KernelHeapFormat::unlink_page_free_objects(PageHead *page) {
    for (auto &subzone : page->subzone_tranveser()) {
        if (subzone.is_end_dc()) continue;
        if (!subzone.objsize || !subzone.end) continue;

        int level = -1;
        for (u32 l = 0; l < SizeClassCount; ++l) {
            if (slot_size(l) == subzone.objsize) {
                level = static_cast<int>(l);
                break;
            }
        }
        if (level < 0) continue;

        for (auto *obj = reinterpret_cast<ObjHeader *>(&subzone + 1);
             reinterpret_cast<u8 *>(obj) < reinterpret_cast<u8 *>(subzone.end);
             obj = reinterpret_cast<ObjHeader *>(
                 reinterpret_cast<u8 *>(obj) + subzone.objsize
             )) {
            if (obj->head_guard != 0) continue;

            ObjHeader *prev = nullptr;
            ObjHeader *cur = sb->free_zones[level].obj_start;
            while (cur) {
                if (cur == obj) {
                    if (prev) prev->next = obj->next;
                    else sb->free_zones[level].obj_start =
                        static_cast<ObjHeader *>(obj->next);
                    if (sb->free_zones[level].free_count)
                        --sb->free_zones[level].free_count;
                    break;
                }
                prev = cur;
                cur = static_cast<ObjHeader *>(cur->next);
            }
        }
    }
}


mem::MemStatus KernelHeap::heap_status() {
    mem::MemStatus re = {{}, {}, {}, {}};
    for (auto &page : rtl::list_tranveser{sb->page_head}) {
        bool first = true;
        for (auto &subzone : page.subzone_tranveser()) {
            // The initial whole-page free zone is a Type::end descriptor too.
            if (first) {
                first = false;
                if (subzone.is_end_dc() && subzone.objsize == 0) {
                    if (!subzone.end) continue;
                    const auto begin = Address{&subzone + 1};
                    const auto end = Address{subzone.end};
                    if (end > begin) {
                        const ByteNum bytes = end - begin;
                        re.total_mem += bytes;
                        re.free_mem += bytes;
                    }
                    continue;
                }
            }

            // The trailing descriptor is only a terminator, not free memory.
            if (subzone.is_end_dc()) continue;
            if (!subzone.end) continue;

            const auto begin = Address{&subzone + 1};
            const auto end = Address{subzone.end};
            if (end <= begin) continue;

            // Unformatted/free subzone: its whole object area is free.
            if (subzone.objsize == 0) {
                const ByteNum bytes = end - begin;
                re.total_mem += bytes;
                re.free_mem += bytes;
                continue;
            }

            // Formatted subzone: walk its slots and read the per-object guard.
            int level = -1;
            for (u32 l = 0; l < SizeClassCount; l++) {
                if (slot_size(l) == subzone.objsize) {
                    level = static_cast<int>(l);
                    break;
                }
            }
            if (level < 0) continue;

            const auto step = ByteNum{subzone.objsize};
            for (auto obj : rtl::range {
                rtl::dynamic_ptr{begin, step},
                rtl::dynamic_ptr{end, step}
            }) {
                re.total_mem += step;
                const auto *head = static_cast<const ObjHeader *>(obj);
                if (!head) continue;
                if (head->head_guard == ObjectHeadGuard) {
                    re.alloced_mem += step;
                    re.used_mem += ByteNum{size_classes[level]};
                } else {
                    re.free_mem += step;
                }
            }
        }
    }

    // Keep the stated invariants even if a page/subzone was corrupted.
    if (re.free_mem > re.total_mem) re.free_mem = re.total_mem;
    if (re.alloced_mem > re.total_mem - re.free_mem) re.alloced_mem = re.total_mem - re.free_mem;
    if (re.used_mem > re.alloced_mem) re.used_mem = re.alloced_mem;
    return re;
}
HotFunc void *KernelHeap::alloc(size_t size) {
    auto level = size_to_level(size);
    if (level == -1) {
        // alloc as page
        const size_t need = size + sizeof(ObjHeader);
        const PageNum pages{
            static_cast<u64>(static_cast<u64>(need) + 4095u) / 4096u
        };
        void *base = memorymanager.alloc({}, need, {.ring = 0});
        if (!base) return nullptr;

        auto box = Pointer<ObjHeader>{static_cast<ObjHeader *>(base)};
        box->pages = pages;
        box->head_guard = ObjectSingalGuard;
        return box+1;
    } else {
        auto &objzone = sb->free_zones[level];
        if (objzone.obj_start == nullptr) {
            // need to new subzone
            if (!createzone(level)) return nullptr;
        }

        // alloc
        auto box = objzone.obj_start;
        if (!box) return nullptr;
        objzone.free_count--;
        objzone.obj_start = box->next;

        // set head and guard; level is read by dlloc, so it goes in after the
        // header construction (the header's union starts as next=nullptr).
        new (box) ObjHeader{.next = nullptr, .head_guard = ObjectHeadGuard};
        box->level = level;
        *reinterpret_cast<u16 *>(
            reinterpret_cast<u8 *>(box + 1) + size_classes[level]
        ) = ObjectTailGuard;

        // init done return
        return box+1;
    }
    return nullptr;
}
HotFunc void KernelHeap::dlloc(void *ptr, size_t) {
    if (!ptr) return;

    auto objhead = static_cast<ObjHeader *>(ptr)-1;
    if (objhead->head_guard == ObjectSingalGuard) {
        objhead->head_guard = 0;
        const PageNum pages = static_cast<PageNum>(objhead->pages);
        const size_t bytes = static_cast<size_t>(
            static_cast<u64>(pages) * 4096u
        );
        memorymanager.dlloc({}, objhead, bytes);
    } else if (objhead->head_guard == ObjectHeadGuard) {
        objhead->head_guard = 0;
        auto &zone = sb->free_zones[objhead->level];
        objhead->next = zone.obj_start;
        zone.obj_start = objhead;
        zone.free_count++;
    }
}
HotFunc void KernelHeap::zip() {
    if (!sb) return;

    PageHead *prev = nullptr;
    PageHead *page = sb->page_head;

    while (page) {
        PageHead *next = page->next;

        // The superblock lives in the first page; that page can never be
        // returned without destroying the heap itself.
        const auto *page_begin = reinterpret_cast<const u8 *>(page);
        const auto *page_end = reinterpret_cast<const u8 *>(page->page_end);
        const auto *sb_ptr = reinterpret_cast<const u8 *>(sb);
        if (sb_ptr >= page_begin && sb_ptr < page_end) {
            prev = page;
            page = next;
            continue;
        }

        if (page_is_empty(page)) {
            unlink_page_free_objects(page);

            if (prev) prev->next = next;
            else sb->page_head = next;

            const size_t bytes = static_cast<size_t>(
                page_end - page_begin
            );
            memorymanager.dlloc({}, page, bytes);
            page = next;
            continue;
        }

        prev = page;
        page = next;
    }
}
//======

void *operator new(size_t size) { return heap.alloc(size); }
void operator delete(void *ptr) { return heap.dlloc(ptr); }
void operator delete(void *ptr, size_t size) { return heap.dlloc(ptr, size); }

void *operator new[](size_t size) { return heap.alloc(size); }
void operator delete[](void *ptr) { return heap.dlloc(ptr); }
void operator delete[](void *ptr, size_t size) { return heap.dlloc(ptr, size); }

/**
 * 扩展对齐分配（编译器为 alignas(N) 且 N > 默认对齐的类型自动选择这一组）。
 *
 * heap 的 payload 至少 4 字节对齐（ObjHeader 8 字节，size class 槽位 8 对齐），
 * 所以可以在数据块前面留一个字存 raw 指针：
 *   p - raw >= align_pad      —— 头部落在块内
 *   p + size <= raw + size + align —— 分配 size + align 就够
 * 释放时用存下的 raw 指针，heap 按指针查 zone，不需要 size。
 */
namespace {
constexpr size_t align_pad = sizeof(void *);

void *aligned_alloc(size_t size, size_t align) {
    void *raw = heap.alloc(size + align);
    if (!raw) return nullptr;

    const auto base = reinterpret_cast<uintptr_t>(raw);
    const auto ptr = (base + align_pad + align - 1) & ~(uintptr_t)(align - 1);

    reinterpret_cast<void **>(ptr)[-1] = raw;
    return reinterpret_cast<void *>(ptr);
}

void aligned_free(void *ptr) {
    if (!ptr) return;
    heap.dlloc(reinterpret_cast<void **>(ptr)[-1]);
}
} // namespace

void *operator new(size_t size, std::align_val_t al) {
    return aligned_alloc(size, static_cast<size_t>(al));
}

void *operator new[](size_t size, std::align_val_t al) {
    return aligned_alloc(size, static_cast<size_t>(al));
}

void operator delete(void *ptr, std::align_val_t) { aligned_free(ptr); }
void operator delete[](void *ptr, std::align_val_t) { aligned_free(ptr); }
void operator delete(void *ptr, size_t, std::align_val_t) { aligned_free(ptr); }
void operator delete[](void *ptr, size_t, std::align_val_t) { aligned_free(ptr); }

/**
 *     ^
 *    | |
 *    | |
 *  ( ) ( )
 */