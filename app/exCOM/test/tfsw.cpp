#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;

    cout << "[t] fsw begin\n";

    const int cr = redos::cluster_create("B:\\T.TXT", 0);
    cout << "[t] create=" << cr << '\n';

    redos::file f;
    if (!f.open("B:\\T.TXT")) {
        cout << "[t] open T.TXT FAILED\n";
        redos::exit();
    }

    const char msg[] = "HELLO";
    const int w = f.write(msg, 0, 5);
    cout << "[t] write(0,5)=" << w << '\n';

    char b[8] = {0};
    const int r = f.read(b, 0, 5);
    cout << "[t] read(0,5)=" << r << " [";
    for (int i = 0; i < r; ++i) cout << b[i];
    cout << "]\n";

    f.close();
    const int del = redos::cluster_delete("B:\\T.TXT");
    cout << "[t] delete=" << del << '\n';

    cout << "[t] fsw end\n";
    redos::exit();
}
