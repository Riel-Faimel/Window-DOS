#include "_paging.hpp"

namespace arch {

void paging::enable_paging(ImageMemoryUnit *prev)
{
    (void)prev;
    u32 eax = 1, ebx = 0, ecx = 0, edx = 0;
    asm volatile ("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (!(edx & (1u << 3))) return;

    for (auto pkg : physicalpage.aloc(PageNum{1}, true)) {
        kernel_pd = static_cast<PageDirectoryEntry *>(
            static_cast<void *>(pkg.base)
        );
        break;
    }
    if (!kernel_pd) return;

    __builtin_memset(kernel_pd, 0, page_size);
    for (u32 i = 0; i < 1024; ++i) {
        PageDirectoryEntry &pde = kernel_pd[i];
        pde.present = 1;
        pde.rw = 1;
        pde.user = 1;
        pde.ps = 1;
        pde.set_frame(i << 22);
    }

    u32 cr4;
    asm volatile ("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (1u << 4); // PSE
    asm volatile ("mov %0, %%cr4" : : "r"(cr4));

    const u32 pd = reinterpret_cast<u32>(kernel_pd);
    asm volatile ("mov %0, %%cr3" : : "r"(pd) : "memory");

    u32 cr0;
    asm volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80010000u; // PG | WP
    asm volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
}

paging::paging(): ImageMemoryUnit{} {}

paging::~paging() {}

void paging::onmod(ImageMemoryUnit *prev) {
    if (!prev) return;

    enable_paging(prev);
    kout << "[IMM] paging\n";
    if (kernel_pd && prev != this) prev->offmod();
}

void paging::offmod()
{
    if (!kernel_pd) return;

    u32 cr3;
    asm volatile ("mov %%cr3, %0" : "=r"(cr3));
    if (cr3 == reinterpret_cast<u32>(kernel_pd)) {
        u32 cr0;
        asm volatile ("mov %%cr0, %0" : "=r"(cr0));
        cr0 &= ~0x80000000u; // clear PG
        asm volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
        asm volatile ("mov %0, %%cr3" : : "r"(0u) : "memory");
    }

    physicalpage.dloc({
        Address{kernel_pd},
        PageNum{1},
    });
    kernel_pd = nullptr;
}

LocalImageMemoryMap *paging::alloc()
{
    if (!kernel_pd) return nullptr;

    PageDirectoryEntry *pd = nullptr;
    for (auto pkg : physicalpage.aloc(PageNum{1}, true)) {
        pd = static_cast<PageDirectoryEntry *>(
            static_cast<void *>(pkg.base)
        );
        break;
    }
    if (!pd) return nullptr;

    __builtin_memset(pd, 0, page_size);
    for (u32 i = 0; i < 1024; ++i) {
        pd[i] = kernel_pd[i];
    }
    return new Local{pd};
}

void paging::dlloc(LocalImageMemoryMap *space)
{
    auto *local = static_cast<Local *>(space);
    if (!local) return;

    PageDirectoryEntry *pd = local->pd();
    if (pd && pd != kernel_pd) {
        physicalpage.dloc({
            Address{pd},
            PageNum{1},
        });
    }
    delete local;
}

bool paging::map(LocalImageMemoryMap *space, ImageMemoryMap mmap, MemAttr attr)
{
    auto *local = static_cast<Local *>(space);
    if (!local || !local->pd()) return false;

    PageDirectoryEntry *pd = local->pd();
    const u32 vaddr = reinterpret_cast<u32>(
        static_cast<void *>(mmap.image)
    );
    const u32 paddr = reinterpret_cast<u32>(
        static_cast<void *>(mmap.preimage)
    );
    const u32 len = static_cast<u32>(
        static_cast<u64>(mmap.len)
    );
    if (!len) return true;

    const bool user = attr.ring != 0;
    const u32 pages = (len + page_size - 1) / page_size;

    auto rollback = [&](u32 done) {
        for (u32 j = 0; j < done; ++j) {
            const u32 vj = vaddr + j * page_size;
            const u32 pde_j = (vj >> 22) & 0x3FF;
            const u32 pte_j = (vj >> 12) & 0x3FF;
            PageDirectoryEntry &pde = pd[pde_j];
            if (!pde.present || pde.ps) continue;
            auto *pt = reinterpret_cast<PageTableEntry *>(pde.frame());
            pt[pte_j] = {};
            asm volatile ("invlpg (%0)" : : "r"(vj) : "memory");
        }
    };

    for (u32 i = 0; i < pages; ++i) {
        const u32 va = vaddr + i * page_size;
        const u32 pa = paddr + i * page_size;

        const u32 pde_i = (va >> 22) & 0x3FF;
        const u32 pte_i = (va >> 12) & 0x3FF;

        PageDirectoryEntry &pde = pd[pde_i];
        if (pde.present) {
            if (!split_pse(pd, pde_i)) {
                rollback(i);
                return false;
            }
        } else {
            auto *pt = alloc_page_table();
            if (!pt) {
                rollback(i);
                return false;
            }
            pde = {};
            pde.present = 1;
            pde.rw = 1;
            pde.user = user ? 1 : 0;
            pde.set_frame(reinterpret_cast<u32>(pt));
        }

        auto *pt = reinterpret_cast<PageTableEntry *>(pde.frame());
        PageTableEntry &pte = pt[pte_i];
        pte = {};
        pte.present = 1;
        pte.rw = attr.write ? 1 : 0;
        pte.user = user ? 1 : 0;
        pte.set_frame(pa);
        asm volatile ("invlpg (%0)" : : "r"(va) : "memory");
    }
    return true;
}

void paging::unmap(LocalImageMemoryMap *space, ImageMemoryMap mmap)
{
    auto *local = static_cast<Local *>(space);
    if (!local || !local->pd()) return;

    PageDirectoryEntry *pd = local->pd();
    const u32 vaddr = reinterpret_cast<u32>(
        static_cast<void *>(mmap.image)
    );
    const u32 len = static_cast<u32>(
        static_cast<u64>(mmap.len)
    );
    const u32 pages = (len + page_size - 1) / page_size;

    bool touched[1024] = {};
    for (u32 i = 0; i < pages; ++i) {
        const u32 va = vaddr + i * page_size;
        const u32 pde_i = (va >> 22) & 0x3FF;
        const u32 pte_i = (va >> 12) & 0x3FF;

        PageDirectoryEntry &pde = pd[pde_i];
        if (!pde.present) continue;
        if (!split_pse(pd, pde_i)) continue;

        auto *pt = reinterpret_cast<PageTableEntry *>(pde.frame());
        pt[pte_i] = {};
        touched[pde_i] = true;
        asm volatile ("invlpg (%0)" : : "r"(va) : "memory");
    }

    for (u32 i = 0; i < 1024; ++i) {
        if (!touched[i]) continue;
        PageDirectoryEntry &pde = pd[i];
        if (!pde.present || pde.ps) continue;

        auto *pt = reinterpret_cast<PageTableEntry *>(pde.frame());
        bool empty = true;
        for (u32 j = 0; j < 1024; ++j) {
            if (pt[j].present) { empty = false; break; }
        }
        if (empty) {
            pde = {};
            physicalpage.dloc({Address{pt}, PageNum{1}});
        }
    }
}

LocalMemSpace *paging::resolve(MemSpace ms) {
    auto *local = static_cast<Local *>(ms.local());
    return static_cast<LocalMemSpace *>(local);
}

} // namespace arch
