#ifndef __kernel_arch_arch_hpp
#define __kernel_arch_arch_hpp

#include <global/type.hpp>
#include <global/memory.hpp>
#include <interface/mem/allocable.hpp>
#include <HL/atomic>
#include <HL/generator>
#include <HL/fixmap>

namespace arch {

struct CPUInfo {
    enum class ArchType : u8 {
        x86, x86_64,
    } arch_type;
    u8 cpu_nums;
    u8 bit_num;
    u8 Segmentation_support : 1;
    u8 paging_support : 1;
    u8 Segmentation_mode : 1; // non-flat model
    u8 paging_mode : 1;
    u8 FPU_suppport : 1;
};

class CPUIndex {
    u16 id;
public:
    CPUIndex(): id{0} {}
    explicit CPUIndex(u16 id_): id{id_} {}
    explicit operator u16 () const { return id; }

    bool operator == (const CPUIndex &oth) const { return id == oth.id; }
    CPUIndex &operator++ () { id++; return *this; }
};

class CPU;
    
extern rtl::fix_map<mem::ProtectMod, mem::ImageMemoryUnit *> IMMModMap;

} // namespace arch 

class CPUList {
    atomic<bool> countorlock{false};
    arch::CPUIndex cpuidcountor{0};
    arch::CPU *root{nullptr};
public:
    arch::CPUIndex append(arch::CPU *cpu);

    auto begin() const { return rtl::list_tranveser{root}.begin(); }
    auto end() const { return rtl::list_tranveser{root}.end(); }

    arch::CPU &operator[] (arch::CPUIndex);
};

extern CPUList cpu_list;

#endif