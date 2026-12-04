#include <thread>

extern "C" {

[[noreturn]] void _Sexit();

}

namespace thread {
    
[[noreturn]] void exit() {
    _Sexit();
};

} // namespace thread 