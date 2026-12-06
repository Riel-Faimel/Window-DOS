#ifndef __include_interface_exec_PCB_hpp
#define __include_interface_exec_PCB_hpp

#include <global/type.hpp>
#include <interface/mem/allocable.hpp>
#include <interface/exec/TCB.hpp>
#include <interface/wm/wh.hpp>
#include <HL/array>
#include <String>

struct PCB {
    String name;
    mem::MemSpace ms;
    TCB *main;
    rtl::array<WinHandle *> handles;
    PCB *parent = nullptr;
    rtl::array<PCB *> child{};
};


#endif