#ifndef __kernel_mm_imm
#define __kernel_mm_imm

#include <global/memory.hpp>
#include <interface/mem/allocable.hpp>
#include <HL/fixmap>
#include <HL/container>
#include <arch/arch.hpp>

class ImageMemoryManager {
    using ProtectMod = mem::ProtectMod;
    using ImageMemoryUnit = mem::ImageMemoryUnit;
    using ImageMemoryMap = mem::ImageMemoryMap;
    using MemSpace = mem::MemSpace;

    rtl::fix_map<ProtectMod, ImageMemoryUnit *> &imu_l;
    union alignas(32u) MemSpaceNode {
        struct MapRecord {
            ImageMemoryMap data;
            MapRecord *next;
        } mr;
        struct SpaceRecord {
            MapRecord *map_l;
            void *local;
            SpaceRecord *fa_n;
            SpaceRecord *next;
            SpaceRecord *son_l;
            ProtectMod mod;
        } sr;

        void *operator new(size_t);
        void operator delete(void *);
    } root;
    static_assert(sizeof(MemSpaceNode) == 32u);

    bool map_prepare(
        MemSpaceNode &, const ImageMemoryMap &, MemSpaceNode::MapRecord **
    );
    bool map_one(MemSpaceNode &, const ImageMemoryMap &, mem::MemAttr);
    void unmap_tree(MemSpaceNode &, const ImageMemoryMap &);

public:

    ImageMemoryManager();
    void append_cpu(arch::CPU &, ProtectMod = ProtectMod::non_protect_non_map);
    MemSpace alloc(MemSpace parent = {}, ProtectMod = ProtectMod::non_protect_non_map);
    void dlloc(MemSpace);
    mem::MapHandle map(MemSpace, ImageMemoryMap, mem::MemAttr);
    void unmap(MemSpace, mem::MapHandle);
    void move(MemSpace ms, ProtectMod from, ProtectMod to);
};

extern ImageMemoryManager imagememorymanager;

#endif