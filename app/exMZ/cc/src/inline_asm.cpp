#include "inline_asm.hpp"

namespace cc {

namespace {

char lower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool same_word(const char* a, const char* b) {
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}

bool alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool digit(char c) { return c >= '0' && c <= '9'; }

int register_index(const char* name) {
    static const char* const names[] = {
        "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"
    };
    for (unsigned i = 0; i < 8; ++i)
        if (same_word(name, names[i])) return static_cast<int>(i);
    return -1;
}

}

InlineAsm::InlineAsm(Emitter& out, Diagnostics& diag, unsigned line)
    : out_(out), diag_(diag), base_line_(line), line_(line) {}

bool InlineAsm::emit8(unsigned value) {
    out_.emit8(value);
    return true;
}

bool InlineAsm::emit32(unsigned value) {
    out_.emit32(value);
    return true;
}

void InlineAsm::fail(const char* message) {
    if (failed_) return;
    diag_.error(line_, message);
    failed_ = true;
}

void InlineAsm::skip_space() {
    while (*at_ == ' ' || *at_ == '\t' || *at_ == '\r') ++at_;
}

void InlineAsm::skip_line() {
    while (*at_ && *at_ != '\n') ++at_;
}

bool InlineAsm::word(char* out, unsigned cap) {
    skip_space();
    unsigned n = 0;
    while (alpha(*at_) || digit(*at_)) {
        if (n + 1 < cap) out[n++] = lower(*at_);
        ++at_;
    }
    if (!n) return false;
    out[n] = '\0';
    return true;
}

int InlineAsm::reg() {
    char name[16];
    if (!word(name, sizeof name)) { fail("register expected"); return -1; }

    const int index = register_index(name);
    if (index < 0) fail("unknown register");
    return index;
}

bool InlineAsm::try_number(unsigned& value) {
    const char* start = at_;
    skip_space();

    bool neg = false;
    if (*at_ == '-') { neg = true; ++at_; }
    else if (*at_ == '+') ++at_;

    unsigned base = 10;
    if (at_[0] == '0' && (at_[1] == 'x' || at_[1] == 'X')) {
        base = 16;
        at_ += 2;
    }

    unsigned n = 0;
    unsigned result = 0;
    while (*at_) {
        unsigned d = 99;
        if (digit(*at_)) d = static_cast<unsigned>(*at_ - '0');
        else if (base == 16 && *at_ >= 'a' && *at_ <= 'f')
            d = static_cast<unsigned>(*at_ - 'a' + 10);
        else if (base == 16 && *at_ >= 'A' && *at_ <= 'F')
            d = static_cast<unsigned>(*at_ - 'A' + 10);
        if (d >= base) break;
        result = result * base + d;
        ++at_;
        ++n;
    }

    if (!n) { at_ = start; return false; }
    value = neg ? 0u - result : result;
    return true;
}

bool InlineAsm::number(unsigned& value) {
    if (try_number(value)) return true;
    fail("number expected");
    return false;
}

bool InlineAsm::comma() {
    skip_space();
    if (*at_ != ',') { fail("',' expected"); return false; }
    ++at_;
    skip_space();
    return true;
}

bool InlineAsm::end_line() {
    skip_space();
    if (*at_ == ';') skip_line();

    if (*at_ == '\n') { ++at_; ++line_; return true; }
    if (*at_ == '\0') return true;

    fail("unexpected text at end of instruction");
    return false;
}

bool InlineAsm::operand(Operand& out) {
    skip_space();
    out = Operand{};
    out.base = -1;

    if (*at_ == '[') {
        ++at_;
        skip_space();
        out.kind = Kind::Mem;

        if (alpha(*at_)) {
            const int base = reg();
            if (base < 0) return false;
            out.base = base;
            skip_space();
        }

        if (*at_ == '+' || *at_ == '-') {
            const char sign = *at_++;
            unsigned value = 0;
            if (!number(value)) return false;
            out.disp = (sign == '-') ? -static_cast<int>(value) : static_cast<int>(value);
        } else if (digit(*at_)) {
            unsigned value = 0;
            if (!number(value)) return false;
            out.disp = static_cast<int>(value);
        }

        skip_space();
        if (*at_ != ']') { fail("']' expected"); return false; }
        ++at_;
        return true;
    }

    if (alpha(*at_)) {
        char name[16];
        if (!word(name, sizeof name)) { fail("operand expected"); return false; }
        const int index = register_index(name);
        if (index < 0) { fail("unknown register"); return false; }
        out.kind = Kind::Reg;
        out.reg = index;
        return true;
    }

    unsigned value = 0;
    if (try_number(value)) {
        out.kind = Kind::Imm;
        out.imm = value;
        return true;
    }

    fail("operand expected");
    return false;
}

void InlineAsm::modrm(unsigned reg_field, const Operand& rm) {
    if (rm.kind == Kind::Reg) {
        emit8(0xC0u | (reg_field << 3) | static_cast<unsigned>(rm.reg));
        return;
    }

    if (rm.base < 0) {
        emit8((reg_field << 3) | 0x05u);
        emit32(static_cast<unsigned>(rm.disp));
        return;
    }

    const int disp = rm.disp;
    unsigned mod = 0;
    if (disp == 0 && rm.base != 5) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;

    emit8((mod << 6) | (reg_field << 3) | static_cast<unsigned>(rm.base));

    if (rm.base == 4) emit8(0x24);   // SIB: base=esp, no index

    if (mod == 1) emit8(static_cast<unsigned>(disp) & 0xFFu);
    else if (mod == 2) emit32(static_cast<unsigned>(disp));
}

bool InlineAsm::mov_instruction() {
    Operand a;
    Operand b;
    if (!operand(a)) return false;
    if (!comma()) return false;
    if (!operand(b)) return false;

    if (a.kind == Kind::Reg && b.kind == Kind::Imm) {
        emit8(0xB8u + static_cast<unsigned>(a.reg));
        emit32(b.imm);
        return end_line();
    }

    if (a.kind == Kind::Reg && (b.kind == Kind::Reg || b.kind == Kind::Mem)) {
        emit8(0x8B);
        modrm(static_cast<unsigned>(a.reg), b);
        return end_line();
    }

    if (a.kind == Kind::Mem && b.kind == Kind::Reg) {
        emit8(0x89);
        modrm(static_cast<unsigned>(b.reg), a);
        return end_line();
    }

    fail("unsupported mov operands");
    return false;
}

bool InlineAsm::alu(unsigned group) {
    const int r = reg();
    if (r < 0) return false;
    if (!comma()) return false;

    unsigned value = 0;
    if (!number(value)) return false;

    emit8(0x81);
    emit8(0xC0u | (group << 3) | static_cast<unsigned>(r));
    emit32(value);
    return end_line();
}

bool InlineAsm::instruction() {
    char name[16];
    if (!word(name, sizeof name)) { fail("instruction expected"); return false; }

    if (same_word(name, "nop")) { emit8(0x90); return end_line(); }
    if (same_word(name, "ret")) { emit8(0xC3); return end_line(); }
    if (same_word(name, "int3")) { emit8(0xCC); return end_line(); }

    if (same_word(name, "int")) {
        unsigned value = 0;
        if (!number(value)) return false;
        if (value > 0xFF) { fail("int vector must be 0..255"); return false; }
        emit8(0xCD);
        emit8(value);
        return end_line();
    }

    if (same_word(name, "mov")) return mov_instruction();

    if (same_word(name, "xor")) {
        const int a = reg();
        if (a < 0) return false;
        if (!comma()) return false;
        const int b = reg();
        if (b < 0) return false;

        emit8(0x31);
        emit8(0xC0u | (static_cast<unsigned>(b) << 3) | static_cast<unsigned>(a));
        return end_line();
    }

    if (same_word(name, "inc") || same_word(name, "dec")) {
        const int r = reg();
        if (r < 0) return false;
        const unsigned op = same_word(name, "inc") ? 0x40u : 0x48u;
        emit8(op + static_cast<unsigned>(r));
        return end_line();
    }

    if (same_word(name, "add")) return alu(0);
    if (same_word(name, "or")) return alu(1);
    if (same_word(name, "and")) return alu(4);
    if (same_word(name, "sub")) return alu(5);
    if (same_word(name, "cmp")) return alu(7);

    if (same_word(name, "push")) {
        unsigned value = 0;
        if (!number(value)) return false;
        emit8(0x68);
        emit32(value);
        return end_line();
    }

    if (same_word(name, "pop")) {
        const int r = reg();
        if (r < 0) return false;
        emit8(0x58u + static_cast<unsigned>(r));
        return end_line();
    }

    fail("unknown instruction");
    return false;
}

bool InlineAsm::assemble(const char* text) {
    at_ = text ? text : "";
    line_ = base_line_;
    failed_ = false;

    while (*at_ && !failed_) {
        skip_space();
        if (!*at_) break;
        if (*at_ == '\n') { ++at_; ++line_; continue; }
        if (*at_ == ';') { skip_line(); continue; }

        if (!instruction()) break;
    }

    if (!failed_ && out_.overflow()) fail("code too large");
    return !failed_;
}

}
