#pragma once

#include <global/type.hpp>
#include <global/memory.hpp>
#include <interface/mem/allocable.hpp>

namespace arch {

using namespace mem;
    
class paging : public ImageMemoryUnit {
    u32 *kernel_pd = nullptr;   // 本实例持有的内核页目录
    // 建内核页目录并开启分页；优先使用旧 IMM 提供的分配。
    void enable_paging(ImageMemoryUnit *prev);
public:
    paging();
    ~paging() override;

    void onmod(ImageMemoryUnit *prev) override;
    void offmod() override;

    void *alloc() override;
    void dlloc(void *) override;

    bool map(void *, ImageMemoryMap, MemAttr) override;
    void unmap(void *, ImageMemoryMap) override;
};

} // namespace 