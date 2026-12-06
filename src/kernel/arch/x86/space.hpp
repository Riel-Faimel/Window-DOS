#pragma once

#include <global/type.hpp>
#include <interface/mem/img_mem.hpp>

namespace arch {

class space : public mem::LocalMemSpace {
public:
    space(u32 cr3_ = 0, u16 ldtr_ = 0): cr3{cr3_}, ldtr{ldtr_} {}

    u32 cr3 = 0;
    u16 ldtr = 0;
};

} // namespace arch
