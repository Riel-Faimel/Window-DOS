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
    
class LocalImageMemoryMap {
public:
    virtual ~LocalImageMemoryMap() = default;
};

class LocalMemSpace {
public:
    virtual ~LocalMemSpace() = default;
};

class ImageMemoryUnit {
public:
    virtual void onmod(ImageMemoryUnit *prev) = 0;
    virtual void offmod() = 0;

    // MemSpace create/delete
    virtual LocalMemSpace *alloc() = 0;
    virtual void dlloc(LocalMemSpace *) = 0;

    // 单次 ImageMemoryMap 的 local；由 unit 创建并随映射销毁。
    virtual LocalImageMemoryMap *map(LocalMemSpace *, ImageMemoryMap, MemAttr) = 0;
    virtual void unmap(LocalMemSpace *, LocalImageMemoryMap *) = 0;

    virtual LocalMemSpace *resolve(MemSpace) = 0;
    virtual ~ImageMemoryUnit() = default;
};
    
} // namespace mem 

#endif