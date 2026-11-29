#include "mm.hpp"
#include <global/macro.hpp>
#include <stdio>
#include <HL/generator>
#include <HL/pointer>
#include <HL/utility>

using namespace mem;

template<>
size_t hash(const ProtectMod &mod) {
    return static_cast<u8>(mod);
}