#ifndef __kernel_mm_imm
#define __kernel_mm_imm

#include <global/memory.hpp>
#include <interface/mem/allocable.hpp>
#include <HL/fixmap>
#include <HL/container>
#include <arch/arch.hpp>

class ImageMemoryManager {

    rtl::fix_map<mem::ProtectMod, mem::ImageMemoryUnit *> &imu_l;
    union alignas(32u) MemSpaceNode {
        struct MapRecord {
            mem::ImageMemoryMap data;
            mem::LocalImageMemoryMap *local;
            MapRecord *next;
            mem::ProtectMod mod;
        } mr;
        struct SpaceRecord {
            MapRecord *map_l;
            mem::LocalMemSpace *local;
            SpaceRecord *fa_n;
            SpaceRecord *next;
            SpaceRecord *son_l;
            mem::ProtectMod mod;
        } sr;

        void *operator new(size_t);
        void operator delete(void *);
    } root;
    static_assert(sizeof(MemSpaceNode) == 32u);

    bool map_prepare(
        MemSpaceNode &, const mem::ImageMemoryMap &, MemSpaceNode::MapRecord **
    );
    bool map_one(MemSpaceNode &, const mem::ImageMemoryMap &, mem::MemAttr);
    void unmap_tree(MemSpaceNode &, const mem::ImageMemoryMap &);

public:

    ImageMemoryManager();
    void append_cpu(arch::CPU &, mem::ProtectMod = mem::ProtectMod::non_protect_non_map);
    mem::MemSpace alloc(mem::MemSpace parent = {}, mem::ProtectMod = mem::ProtectMod::non_protect_non_map);
    mem::LocalMemSpace *resolve(mem::MemSpace);
    void dlloc(mem::MemSpace);
    mem::MapHandle map(mem::MemSpace, mem::ImageMemoryMap, mem::MemAttr);
    void unmap(mem::MemSpace, mem::MapHandle);
    void move(mem::MemSpace ms, mem::ProtectMod from, mem::ProtectMod to);
};

extern ImageMemoryManager imagememorymanager;

#endif