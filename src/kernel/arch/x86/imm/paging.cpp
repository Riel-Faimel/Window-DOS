#include "_paging.hpp"

namespace arch {

void paging::enable_paging(ImageMemoryUnit *prev)
{
    (void)prev;
    u32 eax = 1, ebx = 0, ecx = 0, edx = 0;
    asm volatile ("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (!(edx & (1u << 3))) return;

    for (auto pkg : physicalpage.aloc(PageNum{1}, true)) {
        kernel_pd = static_cast<u32 *>(
            static_cast<void *>(pkg.base)
        );
        break;
    }
    if (!kernel_pd) return;

    __builtin_memset(kernel_pd, 0, page_size);
    for (u32 i = 0; i < 1024; ++i) {
        kernel_pd[i] = (i << 22) | pde_kernel_page;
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

    // 如果当前 CR3 还是本页目录，必须先关闭分页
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

void *paging::alloc()
{
    if (!kernel_pd) return nullptr;

    u32 *pd = nullptr;
    for (auto pkg : physicalpage.aloc(PageNum{1}, true)) {
        pd = static_cast<u32 *>(static_cast<void *>(pkg.base));
        break;
    }
    if (!pd) return nullptr;

    __builtin_memset(pd, 0, page_size);
    for (u32 i = 0; i < 1024; ++i) {
        pd[i] = kernel_pd[i];
    }
    return pd;
}

void paging::dlloc(void *space)
{
    if (!space) return;

    const u32 pd = reinterpret_cast<u32>(space);
    if (pd == 0u || pd == reinterpret_cast<u32>(kernel_pd)) return;

    physicalpage.dloc({
        Address{space},
        PageNum{1},
    });
}

bool paging::map(void *space, ImageMemoryMap mmap, MemAttr attr)
{
    if (!space) return false;

    u32 *pd = static_cast<u32 *>(space);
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

    u32 flags = page_present;
    if (attr.write) flags |= page_rw;
    if (attr.ring != 0) flags |= page_user;
    const u32 table_flags = page_present | page_rw |
        ((attr.ring != 0) ? page_user : 0);

    const u32 pages = (len + page_size - 1) / page_size;

    auto rollback = [&](u32 done) {
        for (u32 j = 0; j < done; ++j) {
            const u32 vj = vaddr + j * page_size;
            const u32 pde_j = (vj >> 22) & 0x3FF;
            const u32 pte_j = (vj >> 12) & 0x3FF;
            if (!(pd[pde_j] & page_present)) continue;
            if (pd[pde_j] & page_ps) continue;
            u32 *ptj = reinterpret_cast<u32 *>(pd[pde_j] & ~0xFFFu);
            ptj[pte_j] = 0;
            asm volatile ("invlpg (%0)" : : "r"(vj) : "memory");
        }
    };

    for (u32 i = 0; i < pages; ++i) {
        const u32 va = vaddr + i * page_size;
        const u32 pa = paddr + i * page_size;

        const u32 pde_i = (va >> 22) & 0x3FF;
        const u32 pte_i = (va >> 12) & 0x3FF;

        if (pd[pde_i] & page_present) {
            if (!split_pse(pd, pde_i, table_flags)) {
                rollback(i);
                return false;
            }
        } else {
            auto *pt = alloc_page_table();
            if (!pt) {
                rollback(i);
                return false;
            }
            pd[pde_i] = reinterpret_cast<u32>(pt) | table_flags;
        }

        u32 *pt = reinterpret_cast<u32 *>(pd[pde_i] & ~0xFFFu);
        pt[pte_i] = (pa & ~0xFFFu) | flags;
        asm volatile ("invlpg (%0)" : : "r"(va) : "memory");
    }
    return true;
}

void paging::unmap(void *space, ImageMemoryMap mmap)
{
    if (!space) return;

    u32 *pd = static_cast<u32 *>(space);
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

        if (!(pd[pde_i] & page_present)) continue;
        if (!split_pse(pd, pde_i, page_flags)) continue;

        u32 *pt = reinterpret_cast<u32 *>(pd[pde_i] & ~0xFFFu);
        pt[pte_i] = 0;
        touched[pde_i] = true;
        asm volatile ("invlpg (%0)" : : "r"(va) : "memory");
    }

    for (u32 i = 0; i < 1024; ++i) {
        if (!touched[i] || !(pd[i] & page_present)) continue;

        u32 *pt = reinterpret_cast<u32 *>(pd[i] & ~0xFFFu);
        bool empty = true;
        for (u32 j = 0; j < 1024; ++j) {
            if (pt[j]) { empty = false; break; }
        }
        if (empty) {
            pd[i] = 0;
            physicalpage.dloc({Address{pt}, PageNum{1}});
        }
    }
}

} // namespace arch
