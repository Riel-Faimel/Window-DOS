#include "start.hpp"
#include "syscall.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;
    using redos::hex;

    cout << "[t] print begin\n";

    cout << "AAA\n";
    cout << "=== renew-DOS shell v2 (ring 3) ===\n";

    for (unsigned i = 0; i < 40; ++i) cout << "0123456789";
    cout << "\n[t] long done\n";

    cout << "[t] nums: " << 0u << ' ' << 12345u << ' ' << -7
         << ' ' << hex{0xBEEF, 4} << '\n';

    cout << "BBB\n";
    cout << "[t] print end\n";

    redos::exit();
}
