#include "paging.hpp"
#include "raw.hpp"
#include "segment.hpp"
#include <arch/arch.hpp>
#include <global/init.hpp>

namespace {

InitPriority(init_order::paging) arch::raw imm_raw;
InitPriority(init_order::paging) arch::segment imm_segment;
InitPriority(init_order::paging) arch::paging imm_paging;

using namespace mem;

constinit rtl::pair<ProtectMod, ImageMemoryUnit *> entry [] = {
    {ProtectMod::lower, &imm_raw},
    {ProtectMod::non_protect_non_map, &imm_raw},
    {ProtectMod::protect_non_map, &imm_segment},
    {ProtectMod::protect_map, &imm_paging},
    {ProtectMod::higher, &imm_paging},
    {ProtectMod::defaul_, &imm_raw}
};
    
} // namespace 

namespace arch {

__attribute__((used))
constinit rtl::fix_map<mem::ProtectMod, mem::ImageMemoryUnit *> IMMModMap = entry;

} // namespace arch
