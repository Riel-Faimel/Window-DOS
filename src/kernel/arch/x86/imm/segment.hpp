#pragma once
#include <interface/mem/allocable.hpp>
#include <mm/phy.hpp>

namespace arch {
    
using namespace mem;

class segment : public ImageMemoryUnit {
public:
    class Local : public LocalImageMemoryMap, public LocalMemSpace {
        u16 selector_;
    public:
        explicit Local(u16 selector): selector_{selector} {}
        u16 selector() const { return selector_; }
    };

    void onmod(ImageMemoryUnit *prev) {
        if (prev) prev->offmod();
    }
    void offmod() {}

    mem::LocalImageMemoryMap *alloc() override;
    void dlloc(mem::LocalImageMemoryMap *) override;

    bool map(mem::LocalImageMemoryMap *, mem::ImageMemoryMap, MemAttr) override;
    void unmap(mem::LocalImageMemoryMap *, mem::ImageMemoryMap) override;

    mem::LocalMemSpace *resolve(mem::MemSpace) override;
};
    
} // namespace arch 