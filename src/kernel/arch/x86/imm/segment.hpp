#pragma once
#include <interface/mem/allocable.hpp>
#include <mm/phy.hpp>
#include "../space.hpp"

namespace arch {
    
using namespace mem;

class segment : public ImageMemoryUnit {
public:
    // 单次 ImageMemoryMap 的 local：该映射在段内的区间。
    class Local : public LocalImageMemoryMap {
        u32 image_;
        u32 len_;
    public:
        Local(u32 image, u32 len): image_{image}, len_{len} {}
        u32 image() const { return image_; }
        u32 len() const { return len_; }
    };

    void onmod(ImageMemoryUnit *prev) {
        if (prev) prev->offmod();
    }
    void offmod() {}

    mem::LocalMemSpace *alloc() override;
    void dlloc(mem::LocalMemSpace *) override;

    mem::LocalImageMemoryMap *map(
        mem::LocalMemSpace *, mem::ImageMemoryMap, MemAttr
    ) override;
    void unmap(mem::LocalMemSpace *, mem::LocalImageMemoryMap *) override;

    mem::LocalMemSpace *resolve(mem::MemSpace) override;

    void enter(mem::LocalMemSpace *) override;
};
    
} // namespace arch 
