#include "start.hpp"
#include "syscall.hpp"
#include "out.hpp"

int main(unsigned argc, char **argv) {
    using redos::cout;

    cout << "[t] targs argc=" << argc << '\n';

    for (unsigned i = 0; i < argc; ++i) {
        const char *s = (argv && argv[i]) ? argv[i] : "(null)";
        cout << "[t] targs argv[" << i << "]='" << s << "'\n";
    }

    return 0;
}
