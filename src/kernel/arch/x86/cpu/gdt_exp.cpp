#include "gdt.hpp"
#include "IDNT.hpp"
#include <stdio>
#include <global/new.hpp>
#include <HL/utility>
#include <global/macro.hpp>

#pragma GCC optimize("Os")

#include <lib32>

namespace arch {
    
extern "C" {
    __attribute__((regparm(1)))
    void fresh_gdt(void *gdt_ptr);
}

void NP_handler(){
    kout << "[ERROR] No segment present\n";
    while(1){asm volatile ("hlt");}
};

void SS_handler(){
    kout << "[ERROR] Stack segment fault\n";
    while(1){asm volatile ("hlt");}
};

GDT::GDT(volatile GDTEntry *entries_init, u16 limit_init, IDT& idt) :
entries(entries_init), limit(limit_init) {
    static_assert(sizeof(GDTEntry) == 8);
    idt.regist(&NP_handler, static_cast<unsigned>(IDNT::_NP));
    idt.regist(&SS_handler, static_cast<unsigned>(IDNT::_SS));
    GDTPtr gdt_ptr;

    for(auto i : rtl::range{8u}){
        reinterpret_cast<volatile unsigned char *>(entries)[i] = 0;
    }
    regist(nullptr, 0xFFFFF, GDTType::Execute_read, 0); //must 0x08
    regist(nullptr, 0xFFFFF, GDTType::Read_write, 0); //must 0x10
    regist(nullptr, 0xFFFFF, GDTType::Execute_read, 3); // 0x18
    regist(nullptr, 0xFFFFF, GDTType::Read_write, 3); // 0x20

    gdt_ptr.limit = sizeof(GDTEntry) * limit - 1;
    gdt_ptr.base = reinterpret_cast<u32>(entries);

    fresh_gdt(&gdt_ptr);
    DebugInfo(kout << "[CPU] GDT: " << gdt_ptr.base << '\n';)
}

unsigned GDT::regist(
    void *Segment_base, u32 Segment_limit, GDT::GDTType Type, u8 ring, 
    bool is1B_or_4K, bool is32_or16, bool is_64_long_mode, 
    bool isnot_System_segment, bool AVL
) {
    for(auto i : rtl::range{(u16)1, limit}){
        if(entries[i].Segment_Descript.exist_segment)continue;
        entries[i].Segment_Descript.Segment_limit_low = reinterpret_cast<u32>(Segment_limit) & 0xFFFF;
        entries[i].Segment_Descript.Base_address_low = reinterpret_cast<u32>(Segment_base) & 0xFFFF;
        entries[i].Segment_Descript.Base_address_middle = (reinterpret_cast<u32>(Segment_base) >> 16) & 0xFF;
        entries[i].Segment_Descript.Type = Type;
        entries[i].Segment_Descript.not_a_system_descriptor = isnot_System_segment ? 1 : 0;
        entries[i].Segment_Descript.ring = ring;
        entries[i].Segment_Descript.exist_segment = 1;
        entries[i].Segment_Descript.Segment_limit_high = (reinterpret_cast<u32>(Segment_limit) >> 16) & 0xF;
        entries[i].Segment_Descript.AVL = AVL;
        entries[i].Segment_Descript.is_64_long_mode = is_64_long_mode ? 1 : 0;
        entries[i].Segment_Descript.is32_or16 = is32_or16 ? 1 : 0;
        entries[i].Segment_Descript.is1B_or_4K = is1B_or_4K ? 1 : 0;
        entries[i].Segment_Descript.Base_address_high = (reinterpret_cast<u32>(Segment_base) >> 24) & 0xFF;
        return i*sizeof(GDTEntry);
    }
    throw "[GDT] table full";
}

unsigned GDT::create_gate(
    void *offset, u16 Segment, GateType type, u8 params_count, u8 ring
) volatile {
    for(unsigned i = 1;i < limit;i++){
        if(entries[i].Call_Gate.exist_Segment)continue;
        entries[i].Call_Gate.exist_Segment = 1;
        entries[i].Call_Gate.not_a_system_descriptor = 0;
        entries[i].Call_Gate.Offset_address_high = (reinterpret_cast<u32>(offset) >> 16) & 0xFFFF;
        entries[i].Call_Gate.Offset_address_low = reinterpret_cast<u32>(offset) & 0xFFFF;
        entries[i].Call_Gate.params_count = params_count;
        entries[i].Call_Gate.ring = ring;
        entries[i].Call_Gate.Segment_selector = Segment;
        entries[i].Call_Gate.Type = type;
        entries[i].Call_Gate.zero = 0;
        return i*sizeof(GDTEntry);
    };
    return 0;
}

bool GDT::set_segment(
    unsigned selector, void *Segment_base, u32 Segment_limit,
    GDTType Type, u8 ring, bool is1B_or_4K
) {
    const unsigned index = selector / sizeof(GDTEntry);
    if (!index || index >= limit) return false;

    auto &d = entries[index].Segment_Descript;
    d.Segment_limit_low = Segment_limit & 0xFFFF;
    d.Base_address_low = reinterpret_cast<u32>(Segment_base) & 0xFFFF;
    d.Base_address_middle =
        (reinterpret_cast<u32>(Segment_base) >> 16) & 0xFF;
    d.Type = Type;
    d.not_a_system_descriptor = 1;
    d.ring = ring;
    d.exist_segment = 1;
    d.Segment_limit_high = (Segment_limit >> 16) & 0xF;
    d.AVL = 0;
    d.is_64_long_mode = 0;
    d.is32_or16 = 1;
    d.is1B_or_4K = is1B_or_4K ? 1 : 0;
    d.Base_address_high =
        (reinterpret_cast<u32>(Segment_base) >> 24) & 0xFF;
    return true;
}

void GDT::clear_segment(unsigned selector) {
    const unsigned index = selector / sizeof(GDTEntry);
    if (!index || index >= limit) return;
    entries[index].nul[0] = 0;
    entries[index].nul[1] = 0;
}

unsigned GDT::create_tss(
    void *base_addr, u32 seg_lim, GDT::GateType type, 
    u8 ring, bool open_4k_granularity
) volatile {
    for (unsigned i = 1;i < limit;i++)
    if(entries[i].TSS.exist_Segment == 0){
        new ((void *)&entries[i]) descrptor::GDTEntry::T {
            .Seg_limit_low = (u16)seg_lim,
            .Base_Address_low = (u16)(reinterpret_cast<u32>(base_addr)),
            .Base_Address_mid = (u8)(reinterpret_cast<u32>(base_addr) >> 16),
            .Type = type, .ring = ring, .exist_Segment = 1,
            .Seg_limit_high = (u8)(seg_lim >> 16),
            .G = (u8)(open_4k_granularity ? 1 : 0),
            .Base_Address_high = (u8)(reinterpret_cast<u32>(base_addr) >> 24),
        };
        return i*sizeof(GDTEntry);
    }
    return 0;
}

} // namespace arch 