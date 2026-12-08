#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "out.hpp"

using redos::cout;
using redos::hex;
using redos::file;
using redos::pipe;

namespace {

bool has_file(const char *path) {
    file f;
    return f.open(path);
}

void test_print() {
    cout << "[t] print begin\n";
    cout << "AAA\n";
    cout << "=== renew-DOS shell v2 (ring 3) ===\n";

    for (unsigned i = 0; i < 40; ++i) cout << "0123456789";
    cout << "\n[t] long done\n";

    cout << "[t] nums: " << 0u << ' ' << 12345u << ' ' << -7
         << ' ' << hex{0xBEEF, 4} << '\n';

    cout << "BBB\n";
    cout << "[t] print end\n";
}

void test_list() {
    cout << "[t] list begin\n";

    file dir;
    if (!dir.open("B:\\")) {
        cout << "[t] open root FAILED\n";
        return;
    }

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

void test_read() {
    cout << "[t] read begin\n";

    file f;
    if (!f.open("B:\\System\\INIT.COM")) {
        cout << "[t] open INIT FAILED\n";
        return;
    }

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

void test_write() {
    cout << "[t] write begin\n";

    const int cr = redos::cluster_create("B:\\A.TXT", 0);
    cout << "[t] create A.TXT=" << cr << '\n';
    if (cr != 0) return;

    file f;
    if (!f.open("B:\\A.TXT")) {
        cout << "[t] open A.TXT FAILED\n";
        return;
    }

    const char msg[] = "HELLO";
    cout << "[t] write(0,5)=" << f.write(msg, 0, 5) << '\n';

    char b[8] = {0};
    const int r = f.read(b, 0, 5);
    cout << "[t] read(0,5)=" << r << " [";
    for (int i = 0; i < r; ++i) cout << b[i];
    cout << "]\n";

    f.close();
    cout << "[t] delete A.TXT=" << redos::cluster_delete("B:\\A.TXT") << '\n';
}

void try_create(const char *path, unsigned attr) {
    cout << "[t] create '" << path << "' attr=" << attr << " -> ";
    const int re = redos::cluster_create(path, attr);
    cout << re << '\n';
    if (re == 0) {
        cout << "[t] delete '" << path << "' -> "
             << redos::cluster_delete(path) << '\n';
    }
}

void test_create() {
    cout << "[t] create begin\n";
    try_create("B:\\AA", 0);
    try_create("B:\\System\\B.TXT", 0);
    try_create("B:\\TD", redos::attr_directory);
    cout << "[t] create end\n";
}

void try_exec(const char *path) {
    cout << "[t] exec['" << path << "'] exists=" << (has_file(path) ? 1 : 0);
    const int re = redos::exec(path);
    cout << " re=" << re << '\n';
    if (re == 0) redos::wait();
}

void try_exec_args(const char *path, unsigned argc, const char *const *argv) {
    cout << "[t] exec['" << path << "'] exists=" << (has_file(path) ? 1 : 0)
         << " argc=" << argc;
    const int re = redos::exec(path, argc, static_cast<const void *>(argv));
    cout << " re=" << re << '\n';
    if (re == 0) redos::wait();
}

void test_exec() {
    cout << "[t] exec begin\n";

    // 无参数：READ/EDIT 会打印 usage 然后退出。
    try_exec("B:\\System\\READ.COM");
    try_exec("B:\\System\\EDIT.COM");

    // 带参数：TARGS 回显 argc/argv，验证 exec 的 argv 拷贝。
    const char *targs_argv[] = {"one", "two", "three"};
    try_exec_args("B:\\System\\TARGS.COM", 3, targs_argv);

    try_exec("B:\\System\\TEXEC.COM");
    try_exec("B:\\TEST\\TEXEC.COM");
    cout << "[t] exec end\n";
}

void test_kbd() {
    cout << "[t] kbd begin\n";

    pipe kbd;
    if (!kbd.open("kbd")) {
        cout << "[t] open kbd FAILED\n";
        return;
    }
    cout << "[t] kbd opened, type keys, q quits\n";

    while (1) {
        char c = 0;
        const int n = kbd.read(&c, 1);

        if (n < 0) { cout << "[t] read error\n"; break; }
        if (n == 0) { cout << "[t] read 0\n"; continue; }

        cout << "[t] got '" << c << "' "
             << hex{static_cast<unsigned char>(c), 2} << '\n';

        if (c == 'q') break;
    }

    cout << "[t] kbd end\n";
}

} // namespace

int main(unsigned, char **) {
    cout << "[t] test init begin\n";

    test_print();
    test_list();
    test_read();
    test_write();
    test_create();
    test_exec();
    test_kbd();

    cout << "[t] test init end\n";
    redos::exit();
}
