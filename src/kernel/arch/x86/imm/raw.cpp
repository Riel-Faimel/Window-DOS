#include "raw.hpp"

namespace arch {

using namespace mem;

namespace {
raw::Local raw_map_local;
}

LocalMemSpace *raw::alloc() { return new Space{}; }

void raw::dlloc(LocalMemSpace *space) {
    delete static_cast<Space *>(space);
}

LocalImageMemoryMap *raw::map(
    LocalMemSpace *, ImageMemoryMap mmap, MemAttr
) {
    // raw 没有页表/段表；只有 identity 映射是真实存在的。
    if (mmap.image != static_cast<void *>(mmap.preimage)) return nullptr;
    return &raw_map_local;
}

void raw::unmap(LocalMemSpace *, LocalImageMemoryMap *) {}

LocalMemSpace *raw::resolve(MemSpace ms) {
    return static_cast<Space *>(ms.local());
}
    
} // namespace arch 
