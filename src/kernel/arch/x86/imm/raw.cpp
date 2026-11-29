#include "raw.hpp"

namespace arch {

void *raw::alloc()
{
    // 没有页表/段表，只需要一个非空标记
    return reinterpret_cast<void *>(1u);
}

void raw::dlloc(void *local)
{
    (void)local;
}

bool raw::map(void *local, ImageMemoryMap mmap, MemAttr attr)
{
    (void)local;
    (void)attr;

    // raw 没有页表/段表；只有 identity 映射是真实存在的。
    return mmap.image == static_cast<void *>(mmap.preimage);
}

void raw::unmap(void *local, ImageMemoryMap mmap)
{
    (void)local;
    (void)mmap;
}
    
} // namespace arch 