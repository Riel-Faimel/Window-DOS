#include "start.hpp"
#include "syscall.hpp"
#include "pipe.hpp"
#include "line.hpp"
#include "out.hpp"

namespace {

using redos::cout;
using redos::hex;

const char *at = nullptr;
bool failed = false;
unsigned nesting = 0;

struct nesting_guard {
    bool ok;
    explicit nesting_guard(unsigned limit) { ok = ++nesting <= limit; }
    ~nesting_guard() { --nesting; }
};

struct variable {
    char name[12];
    int value;
};

variable vars[16];
unsigned var_count = 0;

void skip_space() {
    while (*at == ' ' || *at == '\t') ++at;
}

bool take(char c) {
    skip_space();
    if (*at != c) return false;
    ++at;
    return true;
}

bool parse_expr(int &v);

bool parse_number(int &v) {
    skip_space();

    unsigned base = 10;
    if (at[0] == '0' && (at[1] == 'x' || at[1] == 'X')) {
        base = 16;
        at += 2;
    }

    unsigned value = 0;
    bool any = false;

    while (1) {
        unsigned digit = base;
        if (*at >= '0' && *at <= '9') digit = static_cast<unsigned>(*at - '0');
        else if (base == 16 && *at >= 'a' && *at <= 'f') digit = static_cast<unsigned>(*at - 'a' + 10);
        else if (base == 16 && *at >= 'A' && *at <= 'F') digit = static_cast<unsigned>(*at - 'A' + 10);

        if (digit >= base) break;
        value = value * base + digit;
        any = true;
        ++at;
    }

    if (!any) return false;
    v = static_cast<int>(value);
    return true;
}

int parse_ident(char *out, unsigned cap) {
    skip_space();
    if (!((*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || *at == '_'))
        return 0;

    unsigned n = 0;
    while ((*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') ||
           (*at >= '0' && *at <= '9') || *at == '_') {
        if (n + 1 < cap) out[n++] = *at;
        ++at;
    }
    out[n] = '\0';
    return 1;
}

variable *find_var(const char *name) {
    for (unsigned i = 0; i < var_count; ++i) {
        unsigned k = 0;
        while (vars[i].name[k] && name[k] && vars[i].name[k] == name[k]) ++k;
        if (vars[i].name[k] == '\0' && name[k] == '\0') return &vars[i];
    }
    return nullptr;
}

bool parse_atom(int &v) {
    skip_space();

    bool negate = false;
    for (;;) {
        if (take('-')) { negate = !negate; continue; }
        if (take('+')) continue;
        break;
    }

    bool ok = false;

    if (take('(')) {
        nesting_guard guard(16);
        if (!guard.ok) { failed = true; return false; }
        ok = parse_expr(v) && take(')');
    } else if (*at >= '0' && *at <= '9') {
        ok = parse_number(v);
    } else {
        char name[12];
        if (parse_ident(name, sizeof name)) {
            variable *var = find_var(name);
            if (var) {
                v = var->value;
                ok = true;
            }
        }
    }

    if (!ok) {
        failed = true;
        return false;
    }

    if (negate) v = -v;
    return true;
}

bool parse_term(int &v) {
    if (!parse_atom(v)) return false;

    while (1) {
        skip_space();
        if (*at == '*') {
            ++at;
            int rhs = 0;
            if (!parse_atom(rhs)) return false;
            v *= rhs;
        } else if (*at == '/') {
            ++at;
            int rhs = 0;
            if (!parse_atom(rhs)) return false;
            if (!rhs) { failed = true; return false; }
            v /= rhs;
        } else if (*at == '%') {
            ++at;
            int rhs = 0;
            if (!parse_atom(rhs)) return false;
            if (!rhs) { failed = true; return false; }
            v %= rhs;
        } else {
            return true;
        }
    }
}

bool parse_expr(int &v) {
    if (!parse_term(v)) return false;

    while (1) {
        skip_space();
        if (*at == '+') {
            ++at;
            int rhs = 0;
            if (!parse_term(rhs)) return false;
            v += rhs;
        } else if (*at == '-') {
            ++at;
            int rhs = 0;
            if (!parse_term(rhs)) return false;
            v -= rhs;
        } else {
            return true;
        }
    }
}

void run(const char *line) {
    at = line;
    failed = false;

    const char *save = at;
    char name[12];
    if (parse_ident(name, sizeof name) && take('=')) {
        int value = 0;
        if (!parse_expr(value)) { cout << "error\n"; return; }
        skip_space();
        if (*at) { cout << "error\n"; return; }

        variable *var = find_var(name);
        if (!var) {
            if (var_count >= 16) { cout << "too many variables\n"; return; }
            var = &vars[var_count++];
            unsigned i = 0;
            for (; name[i] && i + 1 < sizeof var->name; ++i) var->name[i] = name[i];
            var->name[i] = '\0';
        }
        var->value = value;
        cout << name << " = " << value << '\n';
        return;
    }

    at = save;
    failed = false;

    int value = 0;
    if (!parse_expr(value)) { cout << "error\n"; return; }
    skip_space();
    if (*at || failed) { cout << "error\n"; return; }

    cout << "= " << value << "  (0x" << hex{static_cast<unsigned>(value), 0} << ")\n";
}

}

int main(unsigned, char **) {
    redos::pipe kbd;
    if (!kbd.open("kbd")) {
        cout << "[calc] no kbd\n";
        return 1;
    }

    cout << "calc: integer expressions (+ - * / % %VAR%, 0x hex), q to quit\n";

    char line[128];
    while (1) {
        cout << "> ";
        redos::read_line(kbd, line, sizeof line);

        const char *p = line;
        while (*p == ' ') ++p;
        if (!*p) continue;
        if (*p == 'q' && (p[1] == '\0' || p[1] == ' ')) break;
        if (*p == 'h' && p[1] == 'e' && p[2] == 'l' && p[3] == 'p' &&
            (p[4] == '\0' || p[4] == ' ')) {
            cout << "  expr | name = expr | q\n"
                    "  variables persist until calc exits\n";
            continue;
        }

        run(line);
    }

    kbd.close();
    return 0;
}
