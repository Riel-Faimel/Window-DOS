#include "krnlheap.hpp"
#include "mm.hpp"
#include <global/macro.hpp>
#include <global/new.hpp>
#include <HL/generator>
#include <HL/utility>
#include <HL/pointer>
#include <exception>
#include <stdio>

namespace {

using namespace mem;

constexpr size_t MemClusterSize = 4096;
constexpr u32 SuperBlockMagic = 'R'|'S'<<8|'B'<<16|'M'<<24;
constexpr u32 PageHeadMagic = 'R'|'P'<<8|'H'<<16|'M'<<24;
constexpr u16 ObjectHeadGuard = 'H'|'G'<<8;
constexpr u16 ObjectTailGuard = 'T'|'G'<<8;
constexpr u16 ObjectSingalGuard = 'S'|'P'<<8;

}