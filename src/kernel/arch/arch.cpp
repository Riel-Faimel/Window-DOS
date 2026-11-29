#include "cpu.hpp"
#include <id/id.hpp>

CPUList cpu_list;

arch::CPU::CPU() {
    interrupt_distributor.append_cpu(*this);
    cpuid = cpu_list.append(this);
}

arch::CPUIndex CPUList::append(arch::CPU *cpu) {
    arch::CPUIndex re;
    auto reg = [cpu]() {
        interrupt_distributor.append_cpu(*cpu);
    };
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