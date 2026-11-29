#include "cpu.hpp"
#include <id/id.hpp>
#include <mm/imm.hpp>

CPUList cpu_list;

arch::CPU::CPU() {
    interrupt_distributor.append_cpu(*this);
        imagememorymanager.append_cpu(*this);
    cpuid = cpu_list.append(this);
}

arch::CPUIndex CPUList::append(arch::CPU *cpu) {
    arch::CPUIndex re;
    while(!countorlock.try_lock()){} {
        if (root == nullptr) {
            root = cpu;
            re = cpuidcountor;
        } else for (auto cpup = root;cpup != nullptr;cpup = cpup->next_node()) {
            if (cpup->next_node() == nullptr) {
                cpup->next_node() = cpu;
                re = cpuidcountor;
                break;
            }
        }
        ++cpuidcountor;
    }
    countorlock.unlock();
    return re;
}

arch::CPU &CPUList::operator[](arch::CPUIndex cpuid) {
    for (auto &cpu : *this) if (cpu.get_id() == cpuid) {
        return cpu;
    }
}