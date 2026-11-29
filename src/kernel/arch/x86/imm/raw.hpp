#pragma once

#include <interface/mem/allocable.hpp>

namespace arch {

using namespace mem;

class raw : public ImageMemoryUnit {
public:
    struct Local : LocalImageMemoryMap, LocalMemSpace {};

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
    
} // namespace arh 