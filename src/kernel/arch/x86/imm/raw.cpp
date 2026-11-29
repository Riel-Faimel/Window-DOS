#include "raw.hpp"

namespace arch {

using namespace mem;

LocalImageMemoryMap *raw::alloc() { return new Local{}; }

void raw::dlloc(LocalImageMemoryMap *local) {
    delete static_cast<Local *>(local);
}

bool raw::map(LocalImageMemoryMap *, ImageMemoryMap mmap, MemAttr) {
    // raw 没有页表/段表；只有 identity 映射是真实存在的。
    return mmap.image == static_cast<void *>(mmap.preimage);
}

void raw::unmap(LocalImageMemoryMap *, ImageMemoryMap) {}

LocalMemSpace *raw::resolve(MemSpace ms) {
    auto *local = static_cast<Local *>(ms.local());
    return static_cast<LocalMemSpace *>(local);
}
    
} // namespace arch 