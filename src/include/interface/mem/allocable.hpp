#ifndef __include_interface_mem_allocable_hpp
#define __include_interface_mem_allocable_hpp

#include <global/memory.hpp>

namespace mem {
    
struct ImageMemoryMap {
    Address image;
    Address preimage;
    ByteNum len;
};

class ImageMemoryManager {
public:
    struct MemAttr {
        u32 want = 0; // image memory address which want to get
        u16 align = 0; // 0 = default 4KB
        u8 ring = 0; // 0 = kernel
        u8 read : 1 = 0;
        u8 write : 1 = 0;
        u8 exec : 1 = 0;
    };

    // MemSpace create/delete
    virtual void *alloc() = 0;
    virtual void dlloc(void *) = 0;

    // alloc memory of MemSpace
    virtual void *alloc(void *, size_t, MemAttr attr) = 0;
    virtual void dlloc(void *, void *, size_t) = 0;

    virtual ~ImageMemoryManager() = default;
};
    
} // namespace mem 

#endif