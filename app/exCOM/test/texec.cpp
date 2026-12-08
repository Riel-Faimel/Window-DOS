#include "start.hpp"
#include "syscall.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;

    cout << "[t] exec begin\n";

    int re = redos::exec("B:\\System\\TPRINT.COM");
    if (re < 0) re = redos::exec("B:\\TEST\\TPRINT.COM");
    cout << "[t] exec=" << re << '\n';

    redos::wait();
    cout << "[t] wait done\n";

    cout << "[t] exec end\n";
    redos::exit();
}
