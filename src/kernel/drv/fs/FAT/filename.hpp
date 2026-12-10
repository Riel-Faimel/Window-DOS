#pragma once

#include <global/type.hpp>
#include "fat_struc.hpp"

namespace {

class _83Name {
    char m_raw[11];
    bool m_ok = false;
    u8 m_nt = 0;

    static bool illegal(u8 c) {
        if (c < 0x20 || c == ' ') return true;
        switch (c) {
        case '"': case '*': case '+': case ',': case '/': case ':':
        case ';': case '<': case '=': case '>': case '?': case '[':
        case '\\': case ']': case '|':
            return true;
        default:
            return false;
        }
    }
    static char upper(char c) {
        if (c >= 'a' && c <= 'z') return static_cast<char>(c - 'a' + 'A');
        return c;
    }
    static char mapped(char c) {
        return static_cast<u8>(c) == 0x05 ? static_cast<char>(0xE5) : c;
    }

public:
    _83Name() {
        for (unsigned i = 0; i < 11; ++i) m_raw[i] = ' ';
    }

    explicit _83Name(const DIR *e, bool apply_nt = false) {
        for (unsigned i = 0; i < 8; ++i) m_raw[i] = e->_8_3FN.name[i];
        for (unsigned i = 0; i < 3; ++i) m_raw[8 + i] = e->_8_3FN.ext[i];
        if (apply_nt) {
            if (e->_8_3FN.re_ & 0x08)
                for (unsigned i = 0; i < 8; ++i)
                    if (m_raw[i] >= 'A' && m_raw[i] <= 'Z')
                        m_raw[i] = static_cast<char>(m_raw[i] - 'A' + 'a');
            if (e->_8_3FN.re_ & 0x10)
                for (unsigned i = 8; i < 11; ++i)
                    if (m_raw[i] >= 'A' && m_raw[i] <= 'Z')
                        m_raw[i] = static_cast<char>(m_raw[i] - 'A' + 'a');
        }
        m_ok = true;
    }

    explicit _83Name(const String &text) {
        for (unsigned i = 0; i < 11; ++i) m_raw[i] = ' ';

        const char *s = text.c_str();
        const unsigned n = text.length();
        if (n == 0) return;

        unsigned dot = n;
        unsigned dots = 0;
        for (unsigned i = 0; i < n; ++i)
            if (s[i] == '.') { dot = i; ++dots; }
        if (dots > 1) return;
        if (dot == 0) return;

        const unsigned base_len = (dot == n) ? n : dot;
        const unsigned ext_len  = (dot == n) ? 0 : n - dot - 1;
        if (base_len == 0 || base_len > 8 || ext_len > 3) return;

        bool base_lower = false, base_upper = false;
        bool ext_lower = false, ext_upper = false;

        for (unsigned i = 0; i < base_len; ++i) {
            const u8 c = static_cast<u8>(s[i]);
            if (illegal(c)) return;
            if (c >= 'a' && c <= 'z') base_lower = true;
            if (c >= 'A' && c <= 'Z') base_upper = true;
            m_raw[i] = upper(static_cast<char>(c));
        }
        for (unsigned i = 0; i < ext_len; ++i) {
            const u8 c = static_cast<u8>(s[dot + 1 + i]);
            if (illegal(c)) return;
            if (c >= 'a' && c <= 'z') ext_lower = true;
            if (c >= 'A' && c <= 'Z') ext_upper = true;
            m_raw[8 + i] = upper(static_cast<char>(c));
        }

        if (ext_len && ext_lower && !ext_upper) m_nt |= 0x10;
        if (base_lower && !base_upper) m_nt |= 0x08;
        if (static_cast<u8>(m_raw[0]) == 0xE5) m_raw[0] = static_cast<char>(0x05);
        m_ok = true;
    }

    bool valid() const { return m_ok; }
    const char *raw() const { return m_raw; }
    u8 nt_flags() const { return m_nt; }

    u8 checksum() const {
        u8 sum = 0;
        for (unsigned i = 0; i < 11; ++i)
            sum = static_cast<u8>(((sum & 1) ? 0x80 : 0) + (sum >> 1) + static_cast<u8>(m_raw[i]));
        return sum;
    }

    bool operator==(const _83Name &other) const {
        if (!m_ok || !other.m_ok) return false;
        for (unsigned i = 0; i < 11; ++i) {
            char a = upper(mapped(m_raw[i]));
            char b = upper(mapped(other.m_raw[i]));
            if (a != b) return false;
        }
        return true;
    }
    bool operator!=(const _83Name &other) const { return !(*this == other); }

    operator String() const {
        char text[13];
        unsigned n = 0;

        for (unsigned i = 0; i < 8; ++i) {
            if (m_raw[i] == ' ') break;
            text[n++] = mapped(m_raw[i]);
        }
        if (m_raw[8] != ' ') {
            text[n++] = '.';
            for (unsigned i = 8; i < 11; ++i) {
                if (m_raw[i] == ' ') break;
                text[n++] = mapped(m_raw[i]);
            }
        }

        return String{text, n};
    }
};

class Path {
    String m_text;
    String m_seg;
    bool m_more = false;

    void advance() {
        const char *s = m_text.c_str();
        unsigned i = 0;
        const unsigned n = m_text.length();
        while (i < n && s[i] == '\\') ++i;
        if (i >= n) {
            m_text = {};
            m_seg = {};
            m_more = false;
            return;
        }
        const unsigned start = i;
        while (i < n && s[i] != '\\') ++i;
        m_seg = String(const_cast<char *>(s + start), i - start);
        m_text = (i < n) ? m_text.substr(static_cast<int>(i + 1)) : String{};
        m_more = true;
    }

public:
    explicit Path(String text): m_text{rtl::move(text)} { advance(); }
    Path(const Path &) = delete;
    Path &operator=(const Path &) = delete;

    operator bool() const { return m_more; }
    const String &operator*() const { return m_seg; }

    Path &operator++() {
        advance();
        return *this;
    }
};

class LFN {
    char *m_text = nullptr;
    unsigned m_len = 0;
    bool m_any = false;
    u8 m_sum = 0;

    void assign(const char *s, unsigned n) {
        if (n > 255) n = 255;

        char *fresh = new char[n + 1];
        for (unsigned i = 0; i < n; ++i)
            fresh[i] = (static_cast<u8>(s[i]) < 0x80) ? s[i] : '?';
        fresh[n] = '\0';

        delete[] m_text;
        m_text = fresh;
        m_len = n;
        m_any = n != 0;
    }

public:
    LFN() = default;

    explicit LFN(const String &name) { assign(name.c_str(), name.length()); }
    explicit LFN(const _83Name &short_name) {
        const String text = short_name;
        assign(text.c_str(), text.length());
    }

    LFN(const LFN &other) { assign(other.m_text ? other.m_text : "", other.m_len); }
    LFN(LFN &&other) noexcept :
        m_text{other.m_text}, m_len{other.m_len}, m_any{other.m_any}, m_sum{other.m_sum} {
        other.m_text = nullptr;
        other.m_len = 0;
        other.m_any = false;
        other.m_sum = 0;
    }

    LFN &operator=(const LFN &other) {
        if (this != &other) assign(other.m_text ? other.m_text : "", other.m_len);
        return *this;
    }
    LFN &operator=(LFN &&other) noexcept {
        if (this != &other) {
            delete[] m_text;

            m_text = other.m_text;
            m_len = other.m_len;
            m_any = other.m_any;
            m_sum = other.m_sum;

            other.m_text = nullptr;
            other.m_len = 0;
            other.m_any = false;
            other.m_sum = 0;
        }
        return *this;
    }

    ~LFN() { delete[] m_text; }

    void reset() {
        delete[] m_text;
        m_text = nullptr;
        m_len = 0;
        m_any = false;
        m_sum = 0;
    }

    bool empty() const { return !m_any; }
    u8 checksum() const { return m_sum; }

    void feed(DIR *e) {
        const unsigned order = e->LFN.order_index & 0x1F;
        if (!order || order > 20) return;

        const unsigned base = (order - 1) * 13;

        if (!m_text) m_text = new char[256]{};

        const u16 *chunks[3] = { e->LFN.first_name, e->LFN.next_name, e->LFN.final_name };
        const unsigned lens[3] = { 5, 6, 2 };

        unsigned at = base;
        bool stop = false;
        for (unsigned c = 0; c < 3; ++c) {
            for (unsigned i = 0; i < lens[c]; ++i) {
                const u16 code = chunks[c][i];
                if (stop) continue;
                if (code == 0 || code == 0xFFFF) { stop = true; continue; }
                if (at >= 255) { stop = true; continue; }
                m_text[at++] = (code < 0x80) ? static_cast<char>(code) : '?';
            }
        }

        if (at > m_len) m_len = at;
        m_text[m_len] = '\0';

        if (e->LFN.order_index & 0x40) m_sum = e->LFN.checksum;
        m_any = true;
    }

    bool operator==(const LFN &other) const {
        if (m_len != other.m_len) return false;

        for (unsigned i = 0; i < m_len; ++i) {
            char a = m_text[i];
            char b = other.m_text[i];
            if (a >= 'a' && a <= 'z') a = static_cast<char>(a - 'a' + 'A');
            if (b >= 'a' && b <= 'z') b = static_cast<char>(b - 'a' + 'A');
            if (a != b) return false;
        }
        return true;
    }
    bool operator!=(const LFN &other) const { return !(*this == other); }

    operator String() const { return String{m_text ? m_text : const_cast<char *>(""), m_len}; }
};

}
