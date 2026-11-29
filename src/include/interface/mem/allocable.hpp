#ifndef __include_interface_mem_allocable_hpp
#define __include_interface_mem_allocable_hpp

#include <global/memory.hpp>

namespace mem {
    
struct ImageMemoryMap {
    Address preimage;
    void *image;
    ByteNum len;

    bool operator== (const ImageMemoryMap &oth) const {
        return image == oth.image && preimage == oth.preimage && len == oth.len;
    }
};

class ImageMemoryUnit {
public:
    virtual void onmod(ImageMemoryUnit *prev) = 0;
    virtual void offmod() = 0;

    // MemSpace create/delete
    virtual void *alloc() = 0;
    virtual void dlloc(void *) = 0;

    virtual bool map(void *, ImageMemoryMap, MemAttr) = 0;
    virtual void unmap(void *, ImageMemoryMap) = 0;

    virtual ~ImageMemoryUnit() = default;
};
    
} // namespace mem 

#endif