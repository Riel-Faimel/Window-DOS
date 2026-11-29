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

LocalMemSpace *segment::alloc()
// MemSpace.local 是段选择子
{
    GDT *gdt = current_gdt();
    if (!gdt) return nullptr;

    const unsigned selector = gdt->regist(
        nullptr, 0xFFFFF, descrptor::DType::Read_write, 0
    );
    if (!selector) return nullptr;
    return new Space{static_cast<u16>(selector)};
}

void segment::dlloc(LocalMemSpace *space)
{
    auto *local = static_cast<Space *>(space);
    if (!local) return;

    GDT *gdt = current_gdt();
    if (gdt) gdt->clear_segment(local->selector());
    delete local;
}

LocalImageMemoryMap *segment::map(
    LocalMemSpace *space, ImageMemoryMap mmap, MemAttr attr
)
// image / preimage 是相对 local 选择子的段内偏移
{
    auto *space_local = static_cast<Space *>(space);
    if (!space_local || !space_local->selector()) return nullptr;
    const u32 selector = space_local->selector();

    GDT *gdt = current_gdt();
    if (!gdt) return nullptr;

    const u32 image = reinterpret_cast<u32>(mmap.image);
    const u32 preimage = reinterpret_cast<u32>(
        static_cast<void *>(mmap.preimage)
    );
    const u32 len = static_cast<u32>(
        static_cast<u64>(mmap.len)
    );

    if (!len) return new Local{image, 0};
    if (preimage < image) return nullptr;
    if (image + len < image || preimage + len < preimage) return nullptr;

    const u32 base = preimage - image;

    descrptor::DType type = descrptor::DType::Read;
    if (attr.exec) type = descrptor::DType::Execute_read;
    else if (attr.write) type = descrptor::DType::Read_write;

    if (!gdt->set_segment(
        selector,
        reinterpret_cast<void *>(base),
        len - 1,
        type,
        attr.ring,
        true
    )) return nullptr;

    return new Local{image, len};
}

void segment::unmap(
    LocalMemSpace *space, LocalImageMemoryMap *map
) {
    auto *space_local = static_cast<Space *>(space);
    auto *mapped = static_cast<Local *>(map);
    if (!space_local || !mapped) return;

    GDT *gdt = current_gdt();
    if (gdt) gdt->clear_segment(space_local->selector());
    delete mapped;
}

LocalMemSpace *segment::resolve(MemSpace ms) {
    return static_cast<Space *>(ms.local());
}

} // namespace arch
