#include "start.hpp"
#include "syscall.hpp"

int main(unsigned, char **) {
    if (redos::exec("B:\\System\\COMMAND.COM") < 0) {
        redos::print("[init] COMMAND.COM failed\n");
    } else {
        redos::wait();
    }

    redos::exit();
}
