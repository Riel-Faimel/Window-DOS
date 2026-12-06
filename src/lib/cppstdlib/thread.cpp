#include <thread>

extern "C" {

[[noreturn]] void _Sexit();

}

namespace thread {
    
[[noreturn]] void exit() {
    _Sexit();
};

void rest() {
    asm volatile ("int $0x33" ::: "memory");
}

} // namespace thread 