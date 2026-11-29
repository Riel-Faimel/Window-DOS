#include "segment.hpp"
#include <arch/cpu.hpp>

namespace arch {

using namespace mem;

namespace {

GDT *current_gdt() {
    auto &cpu = cpu_list[CPUIndex{0}];
    return &static_cast<x86 &>(cpu).get_gdt();
}

}

LocalImageMemoryMap *segment::alloc()
// MemSpace.local 是段选择子
{
    GDT *gdt = current_gdt();
    if (!gdt) return nullptr;

    const unsigned selector = gdt->regist(
        nullptr, 0xFFFFF, descrptor::DType::Read_write, 0
    );
    if (!selector) return nullptr;
    return new Local{static_cast<u16>(selector)};
}

void segment::dlloc(LocalImageMemoryMap *space)
{
    auto *local = static_cast<Local *>(space);
    if (!local) return;

    GDT *gdt = current_gdt();
    if (!gdt) return;

    gdt->clear_segment(local->selector());
    delete local;
}

bool segment::map(LocalImageMemoryMap *space, ImageMemoryMap mmap, MemAttr attr)
// image / preimage 是相对 local 选择子的段内偏移
{
    auto *local = static_cast<Local *>(space);
    if (!local || !local->selector()) return false;
    const u32 selector = local->selector();

    GDT *gdt = current_gdt();
    if (!gdt) return false;

    const u32 image = reinterpret_cast<u32>(mmap.image);
    const u32 preimage = reinterpret_cast<u32>(
        static_cast<void *>(mmap.preimage)
    );
    const u32 len = static_cast<u32>(
        static_cast<u64>(mmap.len)
    );

    if (!len) return true;
    if (preimage < image) return false;
    if (image + len < image || preimage + len < preimage) return false;

    // 段内偏移 image 要翻译到 preimage。
    const u32 base = preimage - image;

    descrptor::DType type = descrptor::DType::Read;
    if (attr.exec) type = descrptor::DType::Execute_read;
    else if (attr.write) type = descrptor::DType::Read_write;

    return gdt->set_segment(
        selector,
        reinterpret_cast<void *>(base),
        len - 1,
        type,
        attr.ring,
        true
    );
}

void segment::unmap(LocalImageMemoryMap *space, ImageMemoryMap mmap)
{
    (void)mmap;

    auto *local = static_cast<Local *>(space);
    if (!local) return;
    GDT *gdt = current_gdt();
    if (!gdt) return;

    gdt->clear_segment(local->selector());
}

LocalMemSpace *segment::resolve(MemSpace ms) {
    auto *local = static_cast<Local *>(ms.local());
    return static_cast<LocalMemSpace *>(local);
}

} // namespace arch
