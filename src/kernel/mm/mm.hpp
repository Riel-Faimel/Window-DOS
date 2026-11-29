#ifndef __kernel_mm_mm_hpp
#define __kernel_mm_mm_hpp

#include "phy.hpp"
#include "imm.hpp"
#include <global/new.hpp>
#include <global/memory.hpp>
#include <HL/map>

class MemoryManager {
    using ProtectMod = mem::ProtectMod;
    using ImageMemoryManager = mem::ImageMemoryManager;
    using MemSpace = mem::MemSpace;

    rtl::map<ProtectMod, ImageMemoryManager *>map;
public:
    MemoryManager();
    void append(ImageMemoryManager *, ProtectMod = ProtectMod::lower);
    MemSpace alloc(ProtectMod = ProtectMod::lower);
    void dlloc(MemSpace);
    void *alloc(MemSpace, size_t, ImageMemoryManager::MemAttr);
    void dlloc(MemSpace, void *, size_t);
};

extern MemoryManager memorymanager;

#endif