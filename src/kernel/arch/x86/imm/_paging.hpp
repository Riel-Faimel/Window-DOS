#include "paging.hpp"
#include <global/type.hpp>
#include <mm/mm.hpp>
#include <mm/phy.hpp>

#include <stdio>

namespace {

using namespace arch;

constexpr size_t page_size = 4096;

inline PageTableEntry *alloc_page_table() {
    for (auto pkg : physicalpage.aloc(mem::PageNum{1}, true)) {
        auto *pt = static_cast<PageTableEntry *>(
            static_cast<void *>(pkg.base)
        );
        if (!pt) break;
        __builtin_memset(pt, 0, page_size);
        return pt;
    }
    return nullptr;
}

// Split a 4MB PDE into a page table before a 4KB mapping is written.
inline bool split_pse(PageDirectoryEntry *pd, u32 index) {
    PageDirectoryEntry &entry = pd[index];
    if (!entry.ps) return true;

    auto *pt = alloc_page_table();
    if (!pt) return false;

    const u32 base = entry.frame();
    for (u32 i = 0; i < 1024; ++i) {
        PageTableEntry &pte = pt[i];
        pte.present  = entry.present;
        pte.rw       = entry.rw;
        pte.user     = entry.user;
        pte.pwt      = entry.pwt;
        pte.pcd      = entry.pcd;
        pte.accessed = entry.accessed;
        pte.dirty    = 1;
        pte.pat      = 0;
        pte.global   = entry.global;
        pte.avail    = 0;
        pte.set_frame(base + i * page_size);
    }

    entry.ps = 0;
    entry.set_frame(reinterpret_cast<u32>(pt));
    return true;
}

} // namespace
