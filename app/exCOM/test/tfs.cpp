#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    using redos::cout;
    using redos::hex;

    cout << "[t] fs begin\n";

    {
        redos::file dir;
        if (!dir.open("B:\\")) {
            cout << "[t] open root FAILED\n";
        } else {
            unsigned char buf[512];
            const int total = dir.list(buf, sizeof buf);
            cout << "[t] list total=" << total << '\n';

            unsigned at = 0;
            for (int i = 0; i < total; ++i) {
                if (at + sizeof(redos::cluster_entry) > sizeof buf) break;
                const auto *e = reinterpret_cast<const redos::cluster_entry *>(buf + at);

                char name[16] = {0};
                const unsigned len = e->name_len < 15 ? e->name_len : 15;
                for (unsigned k = 0; k < len; ++k) name[k] = e->name[k];

                cout << "[t]  " << name
                     << " attr=" << hex{e->attr, 2}
                     << " size=" << e->size << '\n';

                at = static_cast<unsigned>(
                    reinterpret_cast<const unsigned char *>(e->next()) - buf);
            }
        }
    }

    {
        redos::file f;
        if (!f.open("B:\\System\\INIT.COM")) {
            cout << "[t] open INIT FAILED\n";
        } else {
            unsigned char b[16] = {0};
            const int got = f.read(b, 0, sizeof b);
            cout << "[t] read(0,16)=" << got << '\n';

            cout << "[t] head:";
            for (unsigned i = 0; i < sizeof b; ++i) cout << ' ' << hex{b[i], 2};
            cout << '\n';

            cout << "[t] magic: ";
            for (unsigned i = 0; i < 4; ++i) cout << static_cast<char>(b[i]);
            cout << '\n';

            unsigned char o[4] = {0};
            const int g2 = f.read(o, 8, sizeof o);
            cout << "[t] read(8,4)=" << g2 << " bytes:";
            for (unsigned i = 0; i < sizeof o; ++i) cout << ' ' << hex{o[i], 2};
            cout << '\n';
        }
    }

    cout << "[t] fs end\n";
    redos::exit();
}
