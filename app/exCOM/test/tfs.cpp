// FAT runtime tests for the B: volume (the repo's FAT16 image).
//
// These tests run in ring 3 through the cluster syscalls, so they cover the
// paths the kernel actually uses: path resolution, LFN display/open/delete,
// NTRes lowercase display, 8.3 validation, multi-cluster grow, sparse writes,
// dot/dotdot paths and directory create/delete.
//
// FAT12, non-512-byte sectors, non-512 root-entry counts and FAT mirror
// validation need another image/host harness; they are not forced here.

#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "out.hpp"

namespace {

using redos::cout;

unsigned failures = 0;

void check(bool ok, const char *what) {
    cout << "[t] " << (ok ? "PASS " : "FAIL ") << what << '\n';
    if (!ok) ++failures;
}

void skip(const char *what) {
    cout << "[t] SKIP " << what << '\n';
}

bool same(const unsigned char *a, const unsigned char *b, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

bool all_zero(const unsigned char *a, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        if (a[i]) return false;
    return true;
}

void make_path(char *dst, unsigned cap, const char *base, const char *name) {
    unsigned at = 0;
    while (base[at] && at + 1 < cap) {
        dst[at] = base[at];
        ++at;
    }
    if (at + 1 < cap) dst[at++] = '\\';
    unsigned i = 0;
    while (name[i] && at + 1 < cap) {
        dst[at++] = name[i++];
    }
    dst[at] = '\0';
}

bool name_equal(const redos::cluster_entry *e, const char *name) {
    unsigned n = 0;
    while (name[n]) ++n;
    if (e->name_len != n) return false;
    for (unsigned i = 0; i < n; ++i)
        if (e->name[i] != name[i]) return false;
    return true;
}

bool list_find(const char *path, const char *name,
               unsigned *out_size = nullptr, unsigned *out_attr = nullptr) {
    redos::file dir;
    if (!dir.open(path)) return false;

    alignas(4) unsigned char buf[512];
    const int total = dir.list(buf, sizeof buf);
    if (total < 0) return false;

    unsigned at = 0;
    for (int i = 0; i < total; ++i) {
        if (at + sizeof(redos::cluster_entry) > sizeof buf) break;
        const auto *e = reinterpret_cast<const redos::cluster_entry *>(buf + at);
        const unsigned rec = static_cast<unsigned>(sizeof(redos::cluster_entry)) +
                             ((e->name_len + 3u) & ~3u);
        if (rec < sizeof(redos::cluster_entry) || at + rec > sizeof buf) break;

        if (name_equal(e, name)) {
            if (out_size) *out_size = e->size;
            if (out_attr) *out_attr = e->attr;
            return true;
        }
        at += rec;
    }
    return false;
}

void dump_list(const char *path) {
    redos::file dir;
    if (!dir.open(path)) {
        cout << "[t] list open FAILED: " << path << '\n';
        return;
    }

    alignas(4) unsigned char buf[512];
    const int total = dir.list(buf, sizeof buf);
    cout << "[t] list(" << path << ") total=" << total << '\n';
    if (total < 0) return;

    unsigned at = 0;
    for (int i = 0; i < total; ++i) {
        if (at + sizeof(redos::cluster_entry) > sizeof buf) break;
        const auto *e = reinterpret_cast<const redos::cluster_entry *>(buf + at);
        const unsigned rec = static_cast<unsigned>(sizeof(redos::cluster_entry)) +
                             ((e->name_len + 3u) & ~3u);
        if (rec < sizeof(redos::cluster_entry) || at + rec > sizeof buf) break;

        char name[64] = {0};
        const unsigned len = e->name_len < 63 ? e->name_len : 63;
        for (unsigned k = 0; k < len; ++k) name[k] = e->name[k];

        cout << "[t]  '" << name << "' attr=" << redos::hex{e->attr, 2}
             << " size=" << e->size << '\n';
        at += rec;
    }
}

bool read_at(const char *path, void *buf, unsigned offset, unsigned count, int *got = nullptr) {
    redos::file f;
    if (!f.open(path)) return false;
    const int n = f.read(buf, offset, count);
    if (got) *got = n;
    return n >= 0;
}

void cleanup_stale_root() {
    static const char base[] = "B:\\FT0";
    for (unsigned i = 0; i < 10; ++i) {
        char p[8];
        unsigned at = 0;
        while (base[at] && at + 1 < sizeof p) {
            p[at] = base[at];
            ++at;
        }
        if (at + 1 >= sizeof p) continue;
        p[5] = static_cast<char>('0' + i);
        p[6] = '\0';
        redos::cluster_delete(p);
    }
}

bool make_test_dir(char *dir, unsigned cap) {
    static const char base[] = "B:\\System\\FT0";
    for (unsigned i = 0; i < 10; ++i) {
        unsigned at = 0;
        while (base[at] && at + 1 < cap) {
            dir[at] = base[at];
            ++at;
        }
        if (at + 1 >= cap) return false;
        dir[12] = static_cast<char>('0' + i);
        dir[13] = '\0';

        redos::cluster_delete(dir);
        if (redos::cluster_create(dir, redos::attr_directory) == 0) {
            cout << "[t] test dir=" << dir << '\n';
            return true;
        }
    }
    return false;
}

void cleanup_dir(const char *dir) {
    char p[64];
    make_path(p, sizeof p, dir, "BIG.DAT");       redos::cluster_delete(p);
    make_path(p, sizeof p, dir, "SMALL.TXT");     redos::cluster_delete(p);
    make_path(p, sizeof p, dir, "lower.txt");     redos::cluster_delete(p);
    make_path(p, sizeof p, dir, "README.TXT");    redos::cluster_delete(p);
    make_path(p, sizeof p, dir, "SUB\\F.TXT");    redos::cluster_delete(p);
    make_path(p, sizeof p, dir, "SUB");           redos::cluster_delete(p);
    redos::cluster_delete(dir);
}

void test_root() {
    cout << "[t] root begin\n";
    dump_list("B:\\");

    unsigned size = 0;
    unsigned attr = 0;

    check(list_find("B:\\", "system", &size, &attr) &&
          (attr & redos::attr_directory) && size == 0,
          "root system is lowercase directory");
    check(list_find("B:\\", "$RECYCLE.BIN", &size, &attr) &&
          (attr & redos::attr_directory) && size == 0,
          "root $RECYCLE.BIN");
    check(list_find("B:\\", "System Volume Information", &size, &attr) &&
          (attr & redos::attr_directory) && size == 0,
          "root LFN System Volume Information");

    // The image may be a reduced fixture; these are useful extras, not a
    // precondition for the driver tests below.
    if (list_find("B:\\", "test", &size, &attr))
        check((attr & redos::attr_directory) && size == 0,
              "root test is lowercase directory");
    else
        skip("root test (not in image)");

    if (list_find("B:\\", "game", &size, &attr))
        check((attr & redos::attr_directory) && size == 0,
              "root game is lowercase directory");
    else
        skip("root game (not in image)");

    if (list_find("B:\\", "kernel.bin", &size, &attr))
        check((attr & 0x20) && size == 218831,
              "root kernel.bin lowercase/size/archive");
    else {
        skip("root kernel.bin (not in image)");
        cout << "[t] WARN baseline root entries are missing; image may be dirty\n";
    }

    check(list_find("B:", "system", &size, &attr) &&
          (attr & redos::attr_directory),
          "B: root path");

    cout << "[t] root end\n";
}

void test_paths() {
    cout << "[t] paths begin\n";

    unsigned char a[16] = {0};
    unsigned char b[16] = {0};
    int got = 0;

    check(read_at("B:\\System\\INIT.COM", a, 0, sizeof a, &got) && got == 16,
          "open B:\\System\\INIT.COM");
    check(read_at("B:SYSTEM\\init.com", b, 0, sizeof b, &got) && got == 16 &&
          same(a, b, 16),
          "no-leading-backslash path + case");

    unsigned size = 0;
    unsigned attr = 0;
    const bool dot_listed =
        list_find("B:\\SYSTEM\\.", "init.com", &size, &attr) ||
        list_find("B:\\SYSTEM\\.", "INIT.COM", &size, &attr);
    check(dot_listed && size > 0 && (attr & 0x20),
          "open directory through .");
    check(list_find("B:\\SYSTEM\\..", "system", &size, &attr) &&
          (attr & redos::attr_directory),
          "open directory through ..");
    check(list_find("B:\\System Volume Information", "WPSettings.dat",
                    &size, &attr) && size == 12 && (attr & 0x20),
          "LFN directory child WPSettings.dat");
    check(list_find("B:\\System Volume Information", "IndexerVolumeGuid",
                    &size, &attr) && size == 76 && (attr & 0x20),
          "LFN directory child IndexerVolumeGuid");
    if (list_find("B:\\System Volume Information", "AadRecoveryPasswordDelete",
                  &size, &attr))
        check((attr & redos::attr_directory),
              "LFN directory child directory");
    else
        skip("LFN directory child directory (not in image)");
    check(read_at("B:\\System Volume Information\\WPSettings.dat",
                  a, 0, 12, &got) && got == 12,
          "read through LFN directory");
    check(read_at("B:\\SYSTEM\\..\\System Volume Information\\WPSettings.dat",
                  b, 0, 12, &got) && got == 12 && same(a, b, 12),
          ".. path through SYSTEM matches direct LFN path");

    cout << "[t] paths end\n";
}

void test_basic(const char *dir) {
    cout << "[t] basic begin\n";
    char p[64];
    unsigned size = 0;
    unsigned attr = 0;

    make_path(p, sizeof p, dir, "SMALL.TXT");
    check(redos::cluster_create(p, 0) == 0, "create SMALL.TXT");
    check(redos::cluster_create(p, 0) == -1, "create existing rejected");

    redos::file f;
    check(f.open(p), "open SMALL.TXT");
    const char hello[] = "HELLO";
    const char xyz[] = "XYZ";
    check(f.write(hello, 0, 5) == 5, "write HELLO");
    check(f.write(xyz, 10, 3) == 3, "sparse write at 10");

    unsigned char b[16] = {0};
    const int n = f.read(b, 0, 13);
    check(n == 13, "read back extended file");
    check(n == 13 && b[0] == 'H' && b[1] == 'E' && b[2] == 'L' &&
          b[3] == 'L' && b[4] == 'O',
          "read HELLO");
    check(all_zero(b + 5, 5), "gap is zero-filled");
    check(b[10] == 'X' && b[11] == 'Y' && b[12] == 'Z', "read XYZ at 10");
    check(f.read(b, 13, 1) == 0, "read past EOF returns 0");
    check(f.read(b, 12, 1) == 1 && b[0] == 'Z', "read last byte");
    f.close();

    check(list_find(dir, "SMALL.TXT", &size, &attr) &&
          size == 13 && (attr & 0x20),
          "SMALL.TXT size/archive after write");

    cout << "[t] basic end\n";
}

void test_names(const char *dir) {
    cout << "[t] names begin\n";
    char p[64];
    unsigned size = 0;
    unsigned attr = 0;

    make_path(p, sizeof p, dir, "lower.txt");
    check(redos::cluster_create(p, 0) == 0, "create lowercase name");
    check(list_find(dir, "lower.txt", &size, &attr) &&
          size == 0 && (attr & 0x20),
          "NTRes lowercase display");
    check(!list_find(dir, "LOWER.TXT"), "no uppercase duplicate");

    make_path(p, sizeof p, dir, "LOWER.TXT");
    redos::file f;
    check(f.open(p), "case-insensitive open");
    unsigned char b[1] = {0};
    check(f.read(b, 0, 1) == 0, "lowercase file is empty");
    f.close();
    check(redos::cluster_delete(p) == 0, "case-insensitive delete");

    make_path(p, sizeof p, dir, "ReadMe.TXT");
    check(redos::cluster_create(p, 0) == 0, "create mixed-case 8.3");
    check(list_find(dir, "README.TXT", &size, &attr),
          "mixed-case 8.3 stored upper");
    check(redos::cluster_delete(p) == 0, "delete mixed-case 8.3");

    make_path(p, sizeof p, dir, "LongFileName.txt");
    check(redos::cluster_create(p, 0) == 0, "create LFN long name");
    check(list_find(dir, "LongFileName.txt", &size, &attr) &&
          size == 0 && (attr & 0x20),
          "LFN long name listed");
    {
        redos::file lf;
        check(lf.open(p), "open LFN long name");
        check(lf.write("LFN", 0, 3) == 3, "write LFN long name");
        unsigned char lb[3] = {0};
        check(lf.read(lb, 0, 3) == 3 &&
              lb[0] == 'L' && lb[1] == 'F' && lb[2] == 'N',
              "read LFN long name");
        lf.close();
    }
    check(redos::cluster_delete(p) == 0, "delete LFN long name");
    check(!list_find(dir, "LongFileName.txt"), "LFN long name gone");

    make_path(p, sizeof p, dir, "bad+name.txt");
    check(redos::cluster_create(p, 0) == 0, "create LFN plus name");
    check(list_find(dir, "bad+name.txt", &size, &attr),
          "LFN plus name listed");
    check(redos::cluster_delete(p) == 0, "delete LFN plus name");

    make_path(p, sizeof p, dir, "bad|name.txt");
    check(redos::cluster_create(p, 0) == -1, "invalid LFN character rejected");

    make_path(p, sizeof p, dir, "长文件名.txt");
    check(redos::cluster_create(p, 0) == 0, "create non-ASCII LFN name");
    check(list_find(dir, "????????????.txt", &size, &attr),
          "non-ASCII LFN stored as ?");
    make_path(p, sizeof p, dir, "????????????.txt");
    check(redos::cluster_delete(p) == 0, "delete non-ASCII LFN name");

    cout << "[t] names end\n";
}

void test_subdir(const char *dir) {
    cout << "[t] subdir begin\n";
    char sub[32];
    char fpath[64];
    char p[64];
    unsigned size = 0;
    unsigned attr = 0;

    make_path(sub, sizeof sub, dir, "SUB");
    check(redos::cluster_create(sub, redos::attr_directory) == 0,
          "create SUB directory");
    check(list_find(dir, "SUB", &size, &attr) &&
          (attr & redos::attr_directory) && size == 0,
          "SUB listed as directory");

    make_path(fpath, sizeof fpath, sub, "F.TXT");
    check(redos::cluster_create(fpath, 0) == 0, "create SUB\\F.TXT");
    redos::file f;
    check(f.open(fpath), "open SUB\\F.TXT");
    check(f.write("SUB", 0, 3) == 3, "write SUB\\F.TXT");
    f.close();
    check(list_find(sub, "F.TXT", &size, &attr) &&
          size == 3 && (attr & 0x20),
          "SUB\\F.TXT size");

    make_path(p, sizeof p, sub, ".");
    check(list_find(p, "F.TXT", &size, &attr), "list via SUB\\.");
    make_path(p, sizeof p, sub, "..");
    check(list_find(p, "SMALL.TXT", &size, &attr), "list via SUB\\..");

    unsigned char b[8] = {0};
    int got = 0;
    make_path(p, sizeof p, sub, ".\\F.TXT");
    check(read_at(p, b, 0, 3, &got) && got == 3 &&
          b[0] == 'S' && b[1] == 'U' && b[2] == 'B',
          "read via SUB\\.\\F.TXT");
    make_path(p, sizeof p, sub, "..\\SMALL.TXT");
    check(read_at(p, b, 0, 5, &got) && got == 5 &&
          b[0] == 'H' && b[1] == 'E' && b[2] == 'L' && b[3] == 'L' && b[4] == 'O',
          "read via SUB\\..\\SMALL.TXT");

    check(redos::cluster_delete(sub) == -1, "delete non-empty directory fails");
    check(redos::cluster_delete(fpath) == 0, "delete SUB\\F.TXT");
    check(redos::cluster_delete(sub) == 0, "delete empty SUB");
    check(!list_find(dir, "SUB"), "SUB gone");

    cout << "[t] subdir end\n";
}

void test_big(const char *dir) {
    cout << "[t] big begin\n";
    char p[64];
    make_path(p, sizeof p, dir, "BIG.DAT");
    check(redos::cluster_create(p, 0) == 0, "create BIG.DAT");

    auto *a = static_cast<unsigned char *>(redos::alloc(8192));
    auto *b = static_cast<unsigned char *>(redos::alloc(8192));
    if (!a || !b) {
        check(false, "alloc 8192 x2");
        if (a) redos::free(a);
        if (b) redos::free(b);
        return;
    }

    for (unsigned i = 0; i < 3000; ++i)
        a[i] = static_cast<unsigned char>(i * 13u + 7u);

    redos::file f;
    check(f.open(p), "open BIG.DAT");
    check(f.write(a, 0, 3000) == 3000, "write 3000 bytes");
    const unsigned char one = 0xAA;
    check(f.write(&one, 3000, 1) == 1, "extend to 3001");
    const unsigned char tail[4] = {1, 2, 3, 4};
    check(f.write(tail, 5000, 4) == 4, "sparse write at 5000");

    int n = f.read(b, 0, 3000);
    check(n == 3000 && same(a, b, 3000), "read 3000-byte prefix");
    n = f.read(b, 3001, 1000);
    check(n == 1000 && all_zero(b, 1000), "sparse gap is zero");
    n = f.read(b, 5000, 4);
    check(n == 4 && b[0] == 1 && b[1] == 2 && b[2] == 3 && b[3] == 4,
          "read sparse tail");
    check(f.read(b, 5004, 1) == 0, "read past new EOF");
    f.close();

    unsigned size = 0;
    unsigned attr = 0;
    check(list_find(dir, "BIG.DAT", &size, &attr) &&
          size == 5004 && (attr & 0x20),
          "BIG.DAT size 5004");
    check(redos::cluster_delete(p) == 0, "delete BIG.DAT");

    redos::free(b);
    redos::free(a);
    cout << "[t] big end\n";
}

void test_negative(const char *dir) {
    cout << "[t] negative begin\n";
    char p[64];

    redos::file f;
    check(!f.open("B:\\NO_SUCH_FILE.TXT"), "open nonexistent fails");
    check(redos::cluster_delete("B:\\NO_SUCH_FILE.TXT") == -1,
          "delete nonexistent fails");

    make_path(p, sizeof p, dir, ".");
    check(redos::cluster_delete(p) == -1, "delete . fails");

    make_path(p, sizeof p, dir, "SMALL.TXT");
    check(redos::cluster_create(p, 0) == -1, "create existing fails");

    make_path(p, sizeof p, dir, "bad|name.txt");
    check(redos::cluster_create(p, 0) == -1, "invalid LFN character fails again");

    make_path(p, sizeof p, dir, ".\\SMALL.TXT");
    check(redos::cluster_delete(p) == 0, "delete through . path");

    check(!list_find(dir, "SMALL.TXT"), "SMALL.TXT gone");
    cout << "[t] negative end\n";
}

} // namespace

int main(unsigned, char **) {
    cout << "[t] fs begin\n";

    cleanup_stale_root();
    test_root();
    test_paths();

    char dir[16];
    if (!make_test_dir(dir, sizeof dir)) {
        check(false, "make test dir");
    } else {
        test_basic(dir);
        test_names(dir);
        test_subdir(dir);
        test_big(dir);
        test_negative(dir);
        cleanup_dir(dir);
    }

    cout << "[t] failures=" << failures << '\n';
    cout << "[t] fs end\n";
    redos::exit();
}
