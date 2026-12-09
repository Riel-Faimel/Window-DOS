// asm: a deliberately small x86 assembler + exCOM writer.
//
//   asm SOURCE.ASM OUTPUT.COM
//
// The point is the file path: read a text file, assemble a few instructions,
// write a valid exCOM image.  Supported instructions:
//
//   nop, ret, int3, int IMM8
//   mov REG, IMM32
//   xor REG, REG
//   inc REG, dec REG
//   add/sub/and/or/cmp REG, IMM32
//   push IMM32, pop REG
//
// Registers: eax ecx edx ebx esp ebp esi edi.
// IMM may be decimal or 0x-hex.  ';' starts a comment.

#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "out.hpp"

namespace {

using redos::cout;

// The shell passes arguments verbatim.  Make the common B: relative form work.
const char *fix_path(const char *in, char *out, unsigned cap) {
    if (!in || !*in) return in;
    for (const char *q = in; *q; ++q)
        if (*q == ':') return in;

    unsigned n = 0;
    if (n + 1 < cap) out[n++] = 'B';
    if (n + 1 < cap) out[n++] = ':';
    if (n + 1 < cap) out[n++] = '\\';
    if (*in == '\\' || *in == '/') ++in;
    while (*in && n + 1 < cap) out[n++] = *in++;
    out[n] = '\0';
    return out;
}

constexpr unsigned code_base = 0x528;   // 0x500 + 40-byte exCOM header
// Keep the generated app small: the point is read -> assemble -> write, not
// assembling large programs.  A large static BSS also stresses the exCOM
// loader/app memory layout, which is exactly what we do not want here.
constexpr unsigned max_code = 4096;
constexpr unsigned max_source = 4096;

unsigned char *code = nullptr;
char *source = nullptr;

unsigned code_len = 0;
unsigned source_size = 0;
unsigned line_no = 1;
const char *p = nullptr;
bool failed = false;

bool eq(const char *a, const char *b) {
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}

char lower(char c) {
    if (c >= 'A' && c <= 'Z') return static_cast<char>(c - 'A' + 'a');
    return c;
}

bool space(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

void skip_space() {
    while (space(*p)) ++p;
}

void skip_line() {
    while (*p && *p != '\n') ++p;
}

void fail(const char *message) {
    if (failed) return;
    cout << "[asm] line " << line_no << ": " << message << '\n';
    failed = true;
}

bool emit(unsigned v) {
    if (code_len >= max_code) {
        fail("code too large");
        return false;
    }
    code[code_len++] = static_cast<unsigned char>(v);
    return true;
}

bool emit32(unsigned v) {
    if (!emit(v)) return false;
    if (!emit(v >> 8)) return false;
    if (!emit(v >> 16)) return false;
    return emit(v >> 24);
}

bool word(char *out, unsigned cap) {
    skip_space();
    unsigned n = 0;
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
           (*p >= '0' && *p <= '9') || *p == '_') {
        if (n + 1 < cap) out[n++] = lower(*p);
        ++p;
    }
    if (!n) return false;
    out[n] = '\0';
    return true;
}

int reg() {
    char name[16];
    if (!word(name, sizeof name)) {
        fail("register expected");
        return -1;
    }

    static const char *const names[] = {
        "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"
    };
    for (unsigned i = 0; i < 8; ++i)
        if (eq(name, names[i])) return static_cast<int>(i);

    fail("unknown register");
    return -1;
}

bool number(unsigned &value) {
    skip_space();
    bool neg = false;
    if (*p == '-') { neg = true; ++p; }
    else if (*p == '+') ++p;

    unsigned base = 10;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        base = 16;
        p += 2;
    }

    unsigned n = 0;
    unsigned v = 0;
    while (*p) {
        unsigned d = 99;
        if (*p >= '0' && *p <= '9') d = static_cast<unsigned>(*p - '0');
        else if (base == 16 && *p >= 'a' && *p <= 'f')
            d = static_cast<unsigned>(*p - 'a' + 10);
        else if (base == 16 && *p >= 'A' && *p <= 'F')
            d = static_cast<unsigned>(*p - 'A' + 10);
        if (d >= base) break;
        v = v * base + d;
        ++p;
        ++n;
    }

    if (!n) {
        fail("number expected");
        return false;
    }

    value = neg ? 0u - v : v;
    return true;
}

bool comma() {
    skip_space();
    if (*p != ',') {
        fail("',' expected");
        return false;
    }
    ++p;
    skip_space();
    return true;
}

bool end_line() {
    skip_space();
    if (*p == ';') skip_line();

    if (*p == '\n') {
        ++p;
        ++line_no;
        return true;
    }
    if (*p == '\0') return true;

    fail("unexpected text at end of line");
    return false;
}

bool alu(unsigned group) {
    const int r = reg();
    if (r < 0) return false;
    if (!comma()) return false;

    unsigned v = 0;
    if (!number(v)) return false;

    if (!emit(0x81)) return false;
    if (!emit(0xC0u | (group << 3) | static_cast<unsigned>(r))) return false;
    if (!emit32(v)) return false;
    return end_line();
}

bool instruction() {
    char name[16];
    if (!word(name, sizeof name)) {
        fail("instruction expected");
        return false;
    }

    if (eq(name, "nop")) {
        if (!emit(0x90)) return false;
        return end_line();
    }
    if (eq(name, "ret")) {
        if (!emit(0xC3)) return false;
        return end_line();
    }
    if (eq(name, "int3")) {
        if (!emit(0xCC)) return false;
        return end_line();
    }

    if (eq(name, "int")) {
        unsigned v = 0;
        if (!number(v)) return false;
        if (v > 0xFF) { fail("int vector must be 0..255"); return false; }
        if (!emit(0xCD)) return false;
        if (!emit(v)) return false;
        return end_line();
    }

    if (eq(name, "mov")) {
        const int r = reg();
        if (r < 0) return false;
        if (!comma()) return false;
        unsigned v = 0;
        if (!number(v)) return false;
        if (!emit(0xB8u + static_cast<unsigned>(r))) return false;
        if (!emit32(v)) return false;
        return end_line();
    }

    if (eq(name, "xor")) {
        const int a = reg();
        if (a < 0) return false;
        if (!comma()) return false;
        const int b = reg();
        if (b < 0) return false;
        if (!emit(0x31)) return false;
        if (!emit(0xC0u | (static_cast<unsigned>(b) << 3) |
                  static_cast<unsigned>(a))) return false;
        return end_line();
    }

    if (eq(name, "inc") || eq(name, "dec")) {
        const int r = reg();
        if (r < 0) return false;
        const unsigned op = eq(name, "inc") ? 0x40u : 0x48u;
        if (!emit(op + static_cast<unsigned>(r))) return false;
        return end_line();
    }

    if (eq(name, "add")) return alu(0);
    if (eq(name, "or")) return alu(1);
    if (eq(name, "and")) return alu(4);
    if (eq(name, "sub")) return alu(5);
    if (eq(name, "cmp")) return alu(7);

    if (eq(name, "push")) {
        unsigned v = 0;
        if (!number(v)) return false;
        if (!emit(0x68)) return false;
        if (!emit32(v)) return false;
        return end_line();
    }

    if (eq(name, "pop")) {
        const int r = reg();
        if (r < 0) return false;
        if (!emit(0x58u + static_cast<unsigned>(r))) return false;
        return end_line();
    }

    fail("unknown instruction");
    return false;
}

bool assemble() {
    cout << "[asm] assemble begin\n";
    code = static_cast<unsigned char *>(redos::alloc(max_code));
    if (!code) {
        cout << "[asm] code out of memory\n";
        return false;
    }

    // _start: call the user code, then exit through int 0x20.  A trailing ret
    // catches normal fall-through and user ret safely.
    code[0] = 0xE8;
    code[1] = 0x02;
    code[2] = 0;
    code[3] = 0;
    code[4] = 0;
    code[5] = 0xCD;
    code[6] = 0x20;
    code_len = 7;

    p = source;
    line_no = 1;
    failed = false;

    while (*p && !failed) {
        skip_space();
        if (*p == '\n') { ++p; ++line_no; continue; }
        if (*p == ';') { skip_line(); continue; }
        if (!*p) break;
        if (!instruction()) break;
    }

    if (failed) return false;
    if (!emit(0xC3)) return false;
    cout << "[asm] assemble end code=" << code_len << '\n';
    return true;
}

void put32(unsigned char *out, unsigned v) {
    out[0] = static_cast<unsigned char>(v);
    out[1] = static_cast<unsigned char>(v >> 8);
    out[2] = static_cast<unsigned char>(v >> 16);
    out[3] = static_cast<unsigned char>(v >> 24);
}

bool write_all(redos::file &f, const void *buf, unsigned len) {
    cout << "[asm] write_all len=" << len << '\n';
    unsigned done = 0;
    while (done < len) {
        const int put = f.write(static_cast<const unsigned char *>(buf) + done,
                                done, len - done);
        if (put <= 0) return false;
        done += static_cast<unsigned>(put);
    }
    cout << "[asm] write_all done=" << done << '\n';
    return true;
}

bool write_output(const char *path) {
    cout << "[asm] write_output '" << path << "'\n";
    unsigned char header[40];
    put32(header + 0, 0x4D4F4345);   // ECOM
    put32(header + 4, code_base);    // entry
    put32(header + 8, 40);           // text_fileoff
    put32(header + 12, code_base);   // text_start
    put32(header + 16, code_len);   // text_size
    put32(header + 20, 0);           // data_fileoff
    put32(header + 24, 0);           // data_start
    put32(header + 28, 0);           // data_size
    put32(header + 32, 0);           // bss_size
    put32(header + 36, 0);           // bss_start

    cout << "[asm] probe output\n";
    {
        redos::file probe;
        if (probe.open(path)) {
            unsigned size = 0;
            unsigned attr = 0;
            if (probe.stat(size, attr) && (attr & redos::attr_directory)) {
                cout << "[asm] output is a directory: " << path << '\n';
                return false;
            }
        }
    }

    cout << "[asm] delete/create output\n";
    redos::cluster_delete(path);
    if (redos::cluster_create(path, 0) != 0) {
        cout << "[asm] cannot create '" << path << "'\n";
        return false;
    }

    cout << "[asm] open output\n";
    redos::file f;
    if (!f.open(path)) {
        cout << "[asm] cannot open '" << path << "'\n";
        return false;
    }

    cout << "[asm] write header\n";
    if (!write_all(f, header, sizeof header) ||
        !write_all(f, code, code_len)) {
        f.close();
        redos::cluster_delete(path);
        cout << "[asm] write failed\n";
        return false;
    }

    f.close();
    cout << "[asm] output done\n";
    return true;
}

bool read_source(const char *path) {
    cout << "[asm] read_source '" << path << "'\n";
    redos::file f;
    if (!f.open(path)) {
        cout << "[asm] cannot open '" << path << "'\n";
        return false;
    }
    cout << "[asm] source open ok\n";

    unsigned size = 0;
    unsigned attr = 0;
    if (!f.stat(size, attr) || (attr & redos::attr_directory)) {
        f.close();
        cout << "[asm] not a file: '" << path << "'\n";
        return false;
    }
    cout << "[asm] source stat size=" << size << " attr=" << attr << '\n';
    if (size > max_source) {
        f.close();
        cout << "[asm] source too large\n";
        return false;
    }

    source = static_cast<char *>(redos::alloc(max_source + 1));
    if (!source) {
        f.close();
        cout << "[asm] source out of memory\n";
        return false;
    }

    unsigned len = 0;
    while (len < size) {
        const int got = f.read(source + len, len, size - len);
        if (got <= 0) break;
        len += static_cast<unsigned>(got);
    }
    f.close();
    cout << "[asm] source read len=" << len << '\n';

    if (len != size) {
        redos::free(source);
        source = nullptr;
        cout << "[asm] short read\n";
        return false;
    }

    source[len] = '\0';
    source_size = len;
    return true;
}

} // namespace

int main(unsigned argc, char **argv) {
    redos::trace_syscalls = true;
    cout << "[asm] enter\n";
    cout << "[asm] argc=" << argc << '\n';

    if (argc < 2 || !argv || !argv[0] || !argv[1]) {
        cout << "usage: asm SOURCE.ASM OUTPUT.COM\n";
        cout << "  nop ret int mov xor inc dec add sub and or cmp push pop\n";
        return 1;
    }

    char src_path[320];
    char dst_path[320];
    const char *src = fix_path(argv[0], src_path, sizeof src_path);
    const char *dst = fix_path(argv[1], dst_path, sizeof dst_path);

    cout << "[asm] source path='" << src << "'\n";
    cout << "[asm] output path='" << dst << "'\n";

    if (!read_source(src)) {
        if (source) redos::free(source);
        return 1;
    }
    cout << "[asm] source " << source_size << " bytes\n";

    if (!assemble()) {
        if (code) redos::free(code);
        if (source) redos::free(source);
        return 1;
    }
    if (!write_output(dst)) {
        if (code) redos::free(code);
        if (source) redos::free(source);
        return 1;
    }

    cout << "[asm] exCOM " << code_len << " bytes -> " << dst << '\n';
    if (code) redos::free(code);
    if (source) redos::free(source);
    return 0;
}
