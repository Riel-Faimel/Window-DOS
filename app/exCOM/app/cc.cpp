#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "out.hpp"

// cc: a tiny C subset compiler for exCOM.
//
//   cc SOURCE.C OUTPUT.COM
//
// Supported: int/char globals, main(), assignment, arithmetic, if/else,
// goto/labels, return.  Code is emitted for 32-bit x86 and wrapped in the
// 40-byte exCOM header; globals live at BSS_BASE, code starts at 0x528.
char bss[1024];
namespace {

using redos::cout;

// The shell passes arguments verbatim.  cc's source/output are normally used
// from the current B: root, so make the common relative form work.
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

constexpr unsigned code_base = 0x528;   // 0x500 + 40-byte header
// The kernel is loaded at 0x10000.  Generated globals must stay below it;
// putting BSS at 0x10000 made any program with globals overwrite the kernel.
constexpr unsigned bss_base = 0x8000;
constexpr unsigned max_code = bss_base - code_base;

unsigned char *code = nullptr;
unsigned code_len = 0;
unsigned bss_used = 0;
bool failed = false;
unsigned nesting = 0;

/** Bounds parser recursion so a small stack cannot be blown by nesting. */
struct nesting_guard {
    bool ok;
    explicit nesting_guard(unsigned limit) { ok = ++nesting <= limit; }
    ~nesting_guard() { --nesting; }
};

/* ---- symbols -------------------------------------------------------- */

struct symbol {
    char name[16];
    unsigned addr;
    bool is_char;
};

symbol symbols[64];
unsigned symbol_count = 0;

struct label {
    char name[16];
    unsigned pos;
    bool defined;
};

label labels[64];
unsigned label_count = 0;

struct fixup {
    unsigned at;
    unsigned label;
};

fixup fixups[256];
unsigned fixup_count = 0;

/* ---- tokenizer ------------------------------------------------------ */

char *storage = nullptr;
const char *source = nullptr;
const char *cur = nullptr;
unsigned line_no = 1;

char token[32];
int token_kind = 0;   // 0 eof, 1 id, 2 num, 3 char, 4 punct
unsigned token_num = 0;

bool same(const char *a, const char *b) {
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}

void next() {
    static unsigned tokens = 0;
    if (++tokens > 200000) {
        if (!failed) {
            cout << "[cc] line " << line_no << ": too many tokens\n";
            failed = true;
        }
        token_kind = 0;
        return;
    }

    while (*cur) {
        if (*cur == '\n') { ++line_no; ++cur; continue; }
        if (*cur == ' ' || *cur == '\t' || *cur == '\r') { ++cur; continue; }
        if (cur[0] == '/' && cur[1] == '/') {
            while (*cur && *cur != '\n') ++cur;
            continue;
        }
        if (cur[0] == '/' && cur[1] == '*') {
            cur += 2;
            while (*cur && !(cur[0] == '*' && cur[1] == '/')) {
                if (*cur == '\n') ++line_no;
                ++cur;
            }
            if (*cur) cur += 2;
            continue;
        }
        break;
    }

    token[0] = '\0';
    if (!*cur) { token_kind = 0; return; }

    if ((*cur >= 'a' && *cur <= 'z') || (*cur >= 'A' && *cur <= 'Z') || *cur == '_') {
        unsigned n = 0;
        while ((*cur >= 'a' && *cur <= 'z') || (*cur >= 'A' && *cur <= 'Z') ||
               (*cur >= '0' && *cur <= '9') || *cur == '_') {
            if (n + 1 < sizeof token) token[n++] = *cur;
            ++cur;
        }
        token[n] = '\0';
        token_kind = 1;
        return;
    }

    if (*cur >= '0' && *cur <= '9') {
        unsigned base = 10;
        if (cur[0] == '0' && (cur[1] == 'x' || cur[1] == 'X')) { base = 16; cur += 2; }
        unsigned value = 0;
        while (1) {
            unsigned d = 99;
            if (*cur >= '0' && *cur <= '9') d = static_cast<unsigned>(*cur - '0');
            else if (base == 16 && *cur >= 'a' && *cur <= 'f') d = static_cast<unsigned>(*cur - 'a' + 10);
            else if (base == 16 && *cur >= 'A' && *cur <= 'F') d = static_cast<unsigned>(*cur - 'A' + 10);
            if (d >= base) break;
            value = value * base + d;
            ++cur;
        }
        token_num = value;
        token_kind = 2;
        return;
    }

    if (*cur == '\'') {
        ++cur;
        char ch = *cur ? *cur++ : 0;
        if (ch == '\\' && *cur) {
            const char e = *cur++;
            if (e == 'n') ch = '\n';
            else if (e == 't') ch = '\t';
            else if (e == '0') ch = 0;
            else ch = e;
        }
        if (*cur == '\'') ++cur;
        token_num = static_cast<unsigned char>(ch);
        token_kind = 3;
        return;
    }

    static const char *const two[] = {"==", "!=", "<=", ">=", "&&", "||", 0};
    for (unsigned i = 0; two[i]; ++i) {
        if (cur[0] == two[i][0] && cur[1] == two[i][1]) {
            token[0] = two[i][0];
            token[1] = two[i][1];
            token[2] = '\0';
            cur += 2;
            token_kind = 4;
            return;
        }
    }

    token[0] = *cur++;
    token[1] = '\0';
    token_kind = 4;
}

void error(const char *message) {
    if (failed) return;
    cout << "[cc] line " << line_no << ": " << message;
    if (token_kind != 0 && token[0]) cout << " near '" << token << "'";
    cout << '\n';
    failed = true;
}

bool is(const char *s) { return token_kind == 1 && same(token, s); }
bool op(const char *s) { return token_kind == 4 && same(token, s); }

bool accept(const char *s) {
    if (!op(s) && !is(s)) return false;
    next();
    return true;
}

bool expect(const char *s) {
    if (accept(s)) return true;

    cout << "[cc] line " << line_no << ": expected '" << s << "'";
    if (token_kind != 0 && token[0]) cout << ", got '" << token << "'";
    cout << '\n';
    failed = true;
    return false;
}

/* ---- emitter -------------------------------------------------------- */

void emit8(unsigned v) {
    if (code_len >= max_code) {
        if (!failed) {
            cout << "[cc] line " << line_no << ": code too large\n";
            failed = true;
        }
        ++code_len;
        return;
    }
    code[code_len++] = static_cast<unsigned char>(v);
}

void emit32(unsigned v) {
    emit8(v);
    emit8(v >> 8);
    emit8(v >> 16);
    emit8(v >> 24);
}

void make_label(char *out, char prefix, unsigned serial) {
    unsigned k = 0;
    out[k++] = '@';
    out[k++] = prefix;

    char tmp[8];
    unsigned t = 0;
    if (!serial) tmp[t++] = '0';
    while (serial) {
        tmp[t++] = static_cast<char>('0' + serial % 10);
        serial /= 10;
    }
    while (t) out[k++] = tmp[--t];
    out[k] = '\0';
}

unsigned here() { return code_len; }

void patch32(unsigned at, unsigned value) {
    if (at + 4 > max_code) return;
    code[at] = static_cast<unsigned char>(value);
    code[at + 1] = static_cast<unsigned char>(value >> 8);
    code[at + 2] = static_cast<unsigned char>(value >> 16);
    code[at + 3] = static_cast<unsigned char>(value >> 24);
}

unsigned find_label(const char *name) {
    for (unsigned i = 0; i < label_count; ++i)
        if (same(labels[i].name, name)) return i;

    if (label_count >= 64) { error("too many labels"); return 0; }
    unsigned i = label_count++;
    unsigned k = 0;
    for (; name[k] && k + 1 < sizeof labels[i].name; ++k) labels[i].name[k] = name[k];
    labels[i].name[k] = '\0';
    labels[i].pos = 0;
    labels[i].defined = false;
    return i;
}

unsigned add_fixup(unsigned at, unsigned label_index) {
    if (fixup_count >= 256) { error("too many jumps"); return 0; }
    fixups[fixup_count].at = at;
    fixups[fixup_count].label = label_index;
    return fixup_count++;
}

void jump_to(const char *name) {
    const unsigned l = find_label(name);
    emit8(0xE9);
    const unsigned at = here();
    emit32(0);
    add_fixup(at, l);
}

void jump_if_zero(const char *name) {
    const unsigned l = find_label(name);
    emit8(0x0F);
    emit8(0x84);
    const unsigned at = here();
    emit32(0);
    add_fixup(at, l);
}

symbol *find_symbol(const char *name) {
    for (unsigned i = 0; i < symbol_count; ++i)
        if (same(symbols[i].name, name)) return &symbols[i];
    return nullptr;
}

symbol *add_symbol(const char *name, bool is_char) {
    if (find_symbol(name)) { error("duplicate variable"); return nullptr; }
    if (symbol_count >= 64) { error("too many variables"); return nullptr; }

    symbol *s = &symbols[symbol_count++];
    unsigned k = 0;
    for (; name[k] && k + 1 < sizeof s->name; ++k) s->name[k] = name[k];
    s->name[k] = '\0';
    s->is_char = is_char;
    s->addr = bss_base + bss_used;
    bss_used += is_char ? 1 : 4;
    return s;
}

/* ---- expression parser ---------------------------------------------- */

void parse_expression();
void parse_unary();

void load_symbol(const char *name) {
    symbol *s = find_symbol(name);
    if (!s) {
        cout << "[cc] line " << line_no << ": unknown variable '" << name << "'\n";
        failed = true;
        return;
    }

    if (s->is_char) {
        emit8(0x0F); emit8(0xB6); emit8(0x05);
    } else {
        emit8(0x8B); emit8(0x05);
    }
    emit32(s->addr);
}

void store_symbol(const char *name) {
    symbol *s = find_symbol(name);
    if (!s) {
        cout << "[cc] line " << line_no << ": unknown variable '" << name << "'\n";
        failed = true;
        return;
    }

    if (s->is_char) {
        emit8(0xA2);
    } else {
        emit8(0xA3);
    }
    emit32(s->addr);
}

void parse_primary() {
    if (token_kind == 2 || token_kind == 3) {
        emit8(0xB8);
        emit32(token_num);
        next();
        return;
    }
    if (token_kind == 1) {
        char name[16];
        unsigned k = 0;
        for (; token[k] && k + 1 < sizeof name; ++k) name[k] = token[k];
        name[k] = '\0';
        next();
        load_symbol(name);
        return;
    }
    if (accept("(")) {
        nesting_guard guard(24);
        if (!guard.ok) { error("expression nested too deep"); return; }
        parse_expression();
        expect(")");
        return;
    }
    error("bad expression");
}

void parse_unary() {
    bool negate = false;
    while (accept("-")) negate = !negate;

    parse_primary();
    if (negate) {
        emit8(0xF7); emit8(0xD8);   // neg eax
    }
}

void parse_mul() {
    parse_unary();
    while (op("*") || op("/") || op("%")) {
        const char which = token[0];
        next();
        emit8(0x50);                // push eax (left)
        parse_unary();
        emit8(0x59);                // pop ecx (left)

        if (which == '*') {
            emit8(0x0F); emit8(0xAF); emit8(0xC1);   // imul eax, ecx
        } else {
            emit8(0x91);            // xchg eax, ecx  -> eax=left, ecx=right
            emit8(0x99);            // cdq
            emit8(0xF7); emit8(0xF9);               // idiv ecx
            if (which == '%') {
                emit8(0x89); emit8(0xD0);           // mov eax, edx
            }
        }
    }
}

void parse_add() {
    parse_mul();
    while (op("+") || op("-")) {
        const char which = token[0];
        next();
        emit8(0x50);
        parse_mul();
        emit8(0x59);

        if (which == '+') {
            emit8(0x01); emit8(0xC8);   // add eax, ecx
        } else {
            emit8(0x29); emit8(0xC1);   // sub ecx, eax
            emit8(0x89); emit8(0xC8);   // mov eax, ecx
        }
    }
}

void setcc(unsigned cc) {
    emit8(0x0F); emit8(cc); emit8(0xC0);    // setcc al
    emit8(0x0F); emit8(0xB6); emit8(0xC0);  // movzx eax, al
}

void parse_expression() {
    parse_add();

    if (op("==") || op("!=") || op("<") || op("<=") || op(">") || op(">=")) {
        const char *cmp = token;
        char which[3] = {cmp[0], cmp[1], 0};
        next();

        emit8(0x50);
        parse_add();
        emit8(0x59);
        emit8(0x39); emit8(0xC1);   // cmp ecx, eax (left vs right)

        if (which[0] == '=' ) setcc(0x94);          // sete
        else if (which[0] == '!' ) setcc(0x95);      // setne
        else if (which[0] == '<' && which[1] == '=') setcc(0x9E);
        else if (which[0] == '<') setcc(0x9C);
        else if (which[0] == '>' && which[1] == '=') setcc(0x9D);
        else setcc(0x9F);
    }
}

/* ---- statements ------------------------------------------------------ */

void parse_statement();

void parse_declaration(bool is_char) {
    next();
    if (token_kind != 1) { error("expected variable name"); return; }

    char name[16];
    unsigned k = 0;
    for (; token[k] && k + 1 < sizeof name; ++k) name[k] = token[k];
    name[k] = '\0';
    next();

    add_symbol(name, is_char);
    expect(";");
}

void parse_if() {
    next();
    expect("(");
    parse_expression();
    expect(")");

    static unsigned serial = 0;
    char else_label[16];
    char end_label[16];

    const unsigned id = ++serial;
    make_label(else_label, 'E', id);
    make_label(end_label, 'X', id);

    emit8(0x85); emit8(0xC0);       // test eax, eax
    jump_if_zero(else_label);

    parse_statement();

    if (is("else")) {
        jump_to(end_label);
        const unsigned l = find_label(else_label);
        labels[l].pos = here();
        labels[l].defined = true;
        next();
        parse_statement();
        const unsigned e = find_label(end_label);
        labels[e].pos = here();
        labels[e].defined = true;
    } else {
        const unsigned l = find_label(else_label);
        labels[l].pos = here();
        labels[l].defined = true;
    }
}

void parse_statement() {
    if (failed) return;

    nesting_guard guard(32);
    if (!guard.ok) { error("blocks nested too deep"); return; }

    if (op("{")) {
        next();
        while (!op("}") && token_kind != 0 && !failed) parse_statement();
        expect("}");
        return;
    }

    if (accept(";")) return;

    if (is("int")) { parse_declaration(false); return; }
    if (is("char")) { parse_declaration(true); return; }

    if (is("if")) { parse_if(); return; }

    if (is("goto")) {
        next();
        if (token_kind != 1) { error("expected label"); return; }
        char name[16];
        unsigned k = 0;
        for (; token[k] && k + 1 < sizeof name; ++k) name[k] = token[k];
        name[k] = '\0';
        next();
        jump_to(name);
        expect(";");
        return;
    }

    if (is("return")) {
        next();
        if (!op(";")) parse_expression();
        expect(";");
        emit8(0xC3);                // ret
        return;
    }

    if (token_kind == 1) {
        char name[16];
        unsigned k = 0;
        for (; token[k] && k + 1 < sizeof name; ++k) name[k] = token[k];
        name[k] = '\0';
        next();

        if (op(":")) {
            next();
            const unsigned l = find_label(name);
            labels[l].pos = here();
            labels[l].defined = true;
            return;
        }

        if (op("=")) {
            next();
            parse_expression();
            expect(";");
            store_symbol(name);
            return;
        }

        error("expected = or :");
        return;
    }

    error("bad statement");
}

/* ---- output ---------------------------------------------------------- */

void put32(unsigned char *p, unsigned v) {
    p[0] = static_cast<unsigned char>(v);
    p[1] = static_cast<unsigned char>(v >> 8);
    p[2] = static_cast<unsigned char>(v >> 16);
    p[3] = static_cast<unsigned char>(v >> 24);
}

bool write_output(const char *path) {
    unsigned char header[40];
    put32(header + 0, 0x4D4F4345);
    put32(header + 4, code_base);        // entry
    put32(header + 8, 40);               // code_fileoff
    put32(header + 12, code_base);       // code_start
    put32(header + 16, code_len);        // code_size
    put32(header + 20, 0);
    put32(header + 24, 0);
    put32(header + 28, 0);
    put32(header + 32, bss_used);
    put32(header + 36, bss_base);

    redos::cluster_delete(path);
    if (redos::cluster_create(path, 0) != 0) {
        cout << "[cc] cannot create '" << path << "'\n";
        return false;
    }

    redos::file f;
    if (!f.open(path)) {
        cout << "[cc] cannot open '" << path << "'\n";
        return false;
    }

    if (f.write(header, 0, sizeof header) != static_cast<int>(sizeof header) ||
        f.write(code, sizeof header, code_len) != static_cast<int>(code_len)) {
        f.close();
        cout << "[cc] write failed\n";
        return false;
    }

    f.close();
    return true;
}

bool read_source(const char *path) {
    redos::file f;
    if (!f.open(path)) {
        cout << "[cc] cannot open '" << path << "'\n";
        return false;
    }

    unsigned size = 0;
    unsigned attr = 0;
    if (!f.stat(size, attr) || (attr & redos::attr_directory)) {
        f.close();
        cout << "[cc] not a file\n";
        return false;
    }
    if (size > 60000) { f.close(); cout << "[cc] source too large\n"; return false; }

    storage = static_cast<char *>(redos::alloc(60001));
    if (!storage) {
        f.close();
        cout << "[cc] out of source memory\n";
        return false;
    }

    unsigned done = 0;
    while (done < size) {
        const int got = f.read(storage + done, done, size - done);
        if (got <= 0) break;
        done += static_cast<unsigned>(got);
    }
    storage[done] = '\0';
    if (done != size) {
        f.close();
        redos::free(storage);
        storage = nullptr;
        cout << "[cc] short read: got " << done << " of " << size << " bytes\n";
        return false;
    }
    source = storage;
    cur = source;
    f.close();
    return true;
}

}

int main(unsigned argc, char **argv) {
    if (argc < 2 || !argv || !argv[0] || !argv[1]) {
        cout << "usage: cc SOURCE.C OUTPUT.COM\n";
        return 1;
    }

    char src_path[320];
    char dst_path[320];
    const char *src = fix_path(argv[0], src_path, sizeof src_path);
    const char *dst = fix_path(argv[1], dst_path, sizeof dst_path);

    if (!read_source(src)) return 1;

    code = static_cast<unsigned char *>(redos::alloc(max_code));
    if (!code) {
        cout << "[cc] out of code memory\n";
        redos::free(storage);
        storage = nullptr;
        return 1;
    }

    // _start: call main (main follows immediately), then exit.
    emit8(0xE8); emit32(2);
    emit8(0xCD); emit8(0x20);

    line_no = 1;
    next();

    bool in_main = false;
    while (token_kind != 0 && !failed) {
        if (is("int") || is("char") || is("void")) {
            const bool is_char = is("char");
            next();

            if (token_kind != 1) { error("expected name"); break; }

            char name[16];
            unsigned k = 0;
            for (; token[k] && k + 1 < sizeof name; ++k) name[k] = token[k];
            name[k] = '\0';
            const bool first = (k > 0);
            next();

            if (op("(")) {
                if (!first || !same(name, "main")) { error("only main() is supported"); break; }
                next();
                if (is("void")) next();
                expect(")");
                in_main = true;
                parse_statement();
                emit8(0xC3);            // ret, in case main falls off the end
                continue;
            }

            if (op(";")) {
                next();
                add_symbol(name, is_char);
                continue;
            }

            error("bad declaration");
            break;
        }

        if (in_main) {
            parse_statement();
            continue;
        }

        error("declaration expected");
        break;
    }

    if (failed) return 1;

    if (!in_main) { cout << "[cc] no main()\n"; return 1; }

    for (unsigned i = 0; i < fixup_count; ++i) {
        const label &l = labels[fixups[i].label];
        if (!l.defined) { cout << "[cc] undefined label '" << l.name << "'\n"; return 1; }
        patch32(fixups[i].at, l.pos - fixups[i].at - 4);
    }

    if (code_len + code_base >= bss_base) {
        cout << "[cc] code too large\n";
        return 1;
    }

    if (!write_output(dst)) return 1;

    cout << "[cc] " << code_len << " bytes code, " << bss_used << " bytes bss -> "
         << dst << '\n';

    redos::free(code);
    code = nullptr;
    redos::free(storage);
    storage = nullptr;
    return 0;
}
