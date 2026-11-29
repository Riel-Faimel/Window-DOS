#pragma once

#include <interface/mem/allocable.hpp>

namespace arch {

using namespace mem;

class raw : public ImageMemoryUnit {
public:
    void onmod(ImageMemoryUnit *prev) {
        if (prev) prev->offmod();
    }
    void offmod() {}

    void *alloc() override;
    void dlloc(void *) override;

    bool map(void *, mem::ImageMemoryMap, MemAttr) override;
    void unmap(void *, mem::ImageMemoryMap) override;
};
    
} // namespace arh 