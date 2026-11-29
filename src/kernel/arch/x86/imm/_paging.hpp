#include "paging.hpp"
#include <global/type.hpp>
#include <mm/mm.hpp>
#include <mm/phy.hpp>

#include <stdio>

namespace {

constexpr size_t page_size = 4096;
constexpr u32 page_present = 0x001;
constexpr u32 page_rw      = 0x002;
constexpr u32 page_user    = 0x004;
constexpr u32 page_flags   = page_present | page_rw | page_user;

// PDE：P | RW | US | PS
constexpr u32 pde_kernel_page = page_flags | 0x080;
constexpr u32 page_ps = 0x080;

inline u32 *alloc_page_table() {
    for (auto pkg : physicalpage.aloc(mem::PageNum{1}, true)) {
        auto *pt = static_cast<u32 *>(static_cast<void *>(pkg.base));
        if (!pt) break;
        __builtin_memset(pt, 0, page_size);
        return pt;
    }
    return nullptr;
}

inline bool split_pse(u32 *pd, u32 index, u32 flags) {
    u32 old = pd[index];
    if (!(old & page_ps)) return true;

    auto *pt = alloc_page_table();
    if (!pt) return false;

    const u32 base = old & 0xFFC00000u;
    const u32 inherited = (old & 0xFFFu) & ~page_ps;
    for (u32 i = 0; i < 1024; ++i) {
        pt[i] = (base + i * page_size) | inherited;
    }

    pd[index] = reinterpret_cast<u32>(pt) | flags;
    return true;
}

}