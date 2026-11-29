#pragma once

#include <interface/mem/allocable.hpp>

namespace arch {

using namespace mem;

class raw : public ImageMemoryUnit {
public:
    struct Space : LocalMemSpace {};
    struct Local : LocalImageMemoryMap {};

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
};
    
} // namespace arch 
