#include "lexer.hpp"

namespace cc {

Lexer::Lexer(const char* source): at_(source) {}

void Lexer::skip() {
    for (;;) {
        while (*at_ == ' ' || *at_ == '\t' || *at_ == '\r' || *at_ == '\n') {
            if (*at_ == '\n') ++line_;
            ++at_;
        }
        if (at_[0] == '/' && at_[1] == '/') {
            while (*at_ && *at_ != '\n') ++at_;
            continue;
        }
        if (at_[0] == '/' && at_[1] == '*') {
            at_ += 2;
            while (*at_ && !(at_[0] == '*' && at_[1] == '/')) {
                if (*at_ == '\n') ++line_;
                ++at_;
            }
            if (*at_) at_ += 2;
            continue;
        }
        break;
    }
}

void Lexer::next(Token& out) {
    skip();

    out.kind = Tok::Eof;
    out.text[0] = '\0';
    out.num = 0;
    out.line = line_;

    if (!*at_) return;

    const char c = *at_;

    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
        unsigned n = 0;
        while ((*at_ >= 'a' && *at_ <= 'z') || (*at_ >= 'A' && *at_ <= 'Z') ||
               (*at_ >= '0' && *at_ <= '9') || *at_ == '_') {
            if (n + 1 < sizeof out.text) out.text[n++] = *at_;
            ++at_;
        }
        out.text[n] = '\0';
        out.kind = Tok::Id;
        return;
    }

    if (c >= '0' && c <= '9') {
        unsigned base = 10;
        if (at_[0] == '0' && (at_[1] == 'x' || at_[1] == 'X')) {
            base = 16;
            at_ += 2;
        }
        unsigned value = 0;
        for (;;) {
            unsigned d = 99;
            if (*at_ >= '0' && *at_ <= '9') d = static_cast<unsigned>(*at_ - '0');
            else if (base == 16 && *at_ >= 'a' && *at_ <= 'f')
                d = static_cast<unsigned>(*at_ - 'a' + 10);
            else if (base == 16 && *at_ >= 'A' && *at_ <= 'F')
                d = static_cast<unsigned>(*at_ - 'A' + 10);
            if (d >= base) break;
            value = value * base + d;
            ++at_;
        }
        out.num = value;
        out.kind = Tok::Num;
        return;
    }

    if (c == '"') {
        ++at_;
        unsigned n = 0;
        while (*at_ && *at_ != '"') {
            char ch = *at_++;
            if (ch == '\\' && *at_) {
                const char e = *at_++;
                if (e == 'n') ch = '\n';
                else if (e == 't') ch = '\t';
                else if (e == 'r') ch = '\r';
                else if (e == '0') ch = 0;
                else ch = e;
            }
            if (ch && n + 1 < sizeof out.literal) out.literal[n++] = ch;
        }
        if (*at_ == '"') ++at_;
        out.literal[n] = '\0';
        out.kind = Tok::Str;
        return;
    }

    if (c == '\'') {
        ++at_;
        char value = *at_ ? *at_++ : 0;
        if (value == '\\' && *at_) {
            const char e = *at_++;
            if (e == 'n') value = '\n';
            else if (e == 't') value = '\t';
            else if (e == '0') value = 0;
            else value = e;
        }
        if (*at_ == '\'') ++at_;
        out.num = static_cast<unsigned char>(value);
        out.kind = Tok::Char;
        return;
    }

    static const char* const two[] = {
        "==", "!=", "<=", ">=", "&&", "||", "->", nullptr
    };
    for (unsigned i = 0; two[i]; ++i) {
        if (at_[0] == two[i][0] && at_[1] == two[i][1]) {
            out.text[0] = two[i][0];
            out.text[1] = two[i][1];
            out.text[2] = '\0';
            at_ += 2;
            out.kind = Tok::Punct;
            return;
        }
    }

    out.text[0] = *at_++;
    out.text[1] = '\0';
    out.kind = Tok::Punct;
}

}
