#include "_mm.hpp"
using namespace mem;

#pragma GCC optimize("Os")

PhysicalPage physicalpage;
MemoryManager memorymanager;

MemoryManager::MemoryManager(): map{} {}
void MemoryManager::append(ImageMemoryManager *imm, ProtectMod mod) {
    if (!map.exists(mod)) map[mod] = imm;
    else delete imm;
}
MemSpace MemoryManager::alloc(ProtectMod modneed) {
    for (auto [mod, imm] : map) {
        if (mod == modneed)
        return {mod, imm->alloc()};
    }
}
void MemoryManager::dlloc(MemSpace ms) {
    map[ms.mod]->dlloc(ms.localid);
}
void *MemoryManager::alloc(MemSpace ms, size_t size, ImageMemoryManager::MemAttr attr) {
    return map[ms.mod]->alloc(ms.localid, size, attr);
}
void MemoryManager::dlloc(MemSpace ms, void *ptr, size_t size) {
    map[ms.mod]->dlloc(ms.localid, ptr, size);
}

/**
 *     ^
 *    | |
 *    | |
 *  ( ) ( )
 */
