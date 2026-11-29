#include "_inpage.hpp"

namespace arch {

namespace {

constexpr size_t page_size = 4096;
constexpr u32 space_inherit = 0; // 默认构造值：继承当前空间
constexpr u32 space_invalid = 0xFFFFFFFFu;

// PDE：P(0) | RW(1) | US(2) | PS(7)
constexpr u32 pde_kernel_page = 0x87;

} // namespace

/**
 * 建内核页目录并开启分页。分页的全部知识都在这里，不对外暴露。
 *
 * 页目录的内存由本实例持有（kernel_pd），构造函数里从物理页分配器拿，
 * 因为 CR3 要求 4KB 对齐。失败时静默返回、不设 CR0.PG：调用方无法回滚，
 * 但退化成普通堆仍然是正确的行为。
 */
void inpage::enable_paging() {
    u32 eax = 1, ebx = 0, ecx = 0, edx = 0;
    asm volatile ("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (!(edx & (1u << 3))) return; // PSE

    auto gen = physicalpage.aloc(mem::PageNum{1}, true);
    auto it = gen.begin();
    auto end = gen.end();
    if (!(it != end)) return;

    auto pkg = *it;
    kernel_pd = reinterpret_cast<u32 *>(
        static_cast<u32>(static_cast<mem::Pointer<u8>>(pkg.base))
    );
    if (!kernel_pd) return;

    for (u32 i = 0; i < 1024; i++)
        kernel_pd[i] = (i << 22) | pde_kernel_page;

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

inpage::inpage(): ImageMemoryManager{} {
    enable_paging();
}

inpage::~inpage() {
    // 页目录是构造函数为这个实例拿的，析构时还回去。
    if (!kernel_pd) return;
    physicalpage.dloc({
        mem::Address{reinterpret_cast<u32>(kernel_pd)},
        mem::PageNum{1}
    });
    kernel_pd = nullptr;
}

/**
 * 句柄 → (cr3, ldtr)。
 *
 * 非虚函数：这层翻译是 x86 自己的知识，不属于 Allocable 的契约，
 * 只有 x86 在创建线程时调用一次。MemSpace 的取值语义也只在这里解释：
 *   0          继承当前空间
 *   0xFFFFFFFF 无效
 *   其它       页目录物理地址
 */
void inpage::to_hardware(void *space, size_t &cr3, u16 &ldtr) const {
    const u32 id = reinterpret_cast<u32>(space);

    if (id == space_inherit) {
        // 句柄里没有硬件状态，继承只能向 CPU 要。
        asm volatile ("mov %%cr3, %0" : "=r"(cr3));
        asm volatile ("sldt %0" : "=m"(ldtr));
        return;
    }

    cr3 = (id == space_invalid) ? 0 : id;
    ldtr = 0;
}

/* === 空间相关 === */

void *inpage::alloc() {
    u32 *pd;
    for (auto pkg : physicalpage.aloc(mem::PageNum{1}, true)) {
        pd = static_cast<u32 *>(static_cast<mem::Pointer<u32>>(pkg.base));
        __builtin_memset(static_cast<void *>(pd), 0, page_size);
    }
    // copy kernel mem pages
    for (u32 i = 0; i < 1024; i++) pd[i] = kernel_pd[i];
    return pd;
}

void inpage::dlloc(void *space) {
    const u32 pd = reinterpret_cast<u32>(space);
    if (pd == space_inherit || pd == space_invalid) return;
    physicalpage.dloc({mem::Address{pd}, mem::PageNum{1}});
}

void *inpage::alloc(void *space, size_t size, MemAttr attr) {
    // 继承（0）是合法的：就在当前空间里拿页；只有无效句柄拒绝。
    if (reinterpret_cast<u32>(space) == space_invalid || !size) return nullptr;

    const size_t pages = (size + page_size - 1) / page_size;

    auto gen = physicalpage.aloc(mem::PageNum{static_cast<u32>(pages)}, true);
    auto it = gen.begin();
    auto end = gen.end();
    if (!(it != end)) return nullptr;

    auto pkg = *it;
    const u32 base = static_cast<u32>(static_cast<mem::Pointer<u8>>(pkg.base));

    // 指定了地址却没拿到：归还并报"这里放不下"，由调用方决定是否换址重试。
    if (attr.want && base != attr.want) {
        physicalpage.dloc({mem::Address{base}, mem::PageNum{static_cast<u32>(pages)}});
        return nullptr;
    }

    // 恒等映射：物理地址即虚拟地址。
    return reinterpret_cast<void *>(base);
}

void inpage::dlloc(void *space, void *ptr, size_t size) {
    if (reinterpret_cast<u32>(space) == space_invalid || !ptr) return;

    const size_t pages = (size + page_size - 1) / page_size;
    if (!pages) return;

    physicalpage.dloc({
        mem::Address{reinterpret_cast<u32>(ptr)},
        mem::PageNum{static_cast<u32>(pages)}
    });
}

} // namespace arch
