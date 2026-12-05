namespace {

class _83Name {
    char m_raw[11];
    bool m_ok = false;

public:
    _83Name() {
        for (unsigned i = 0; i < 11; ++i) m_raw[i] = ' ';
    }

    explicit _83Name(const DIR *e) {
        m_ok = true;
        for (unsigned i = 0; i < 8; ++i) m_raw[i] = e->_8_3FN.name[i];
        for (unsigned i = 0; i < 3; ++i) m_raw[8 + i] = e->_8_3FN.ext[i];
    }

    explicit _83Name(const String &text) {
        for (unsigned i = 0; i < 11; ++i) m_raw[i] = ' ';

        const char *s = text.c_str();
        const unsigned n = text.length();

        unsigned dot = n;
        for (unsigned i = 0; i < n; ++i) if (s[i] == '.') dot = i;

        unsigned k = 0;
        for (unsigned i = 0; i < n; ++i) {
            if (i == dot) { k = 8; continue; }

            char c = s[i];
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            if (c == ' ' || c == '.' || c == '\\' || c == ':' || c == '*' || c == '?') return;

            if (i < dot) {
                if (k >= 8) continue;
            } else {
                if (k >= 11) break;
            }
            m_raw[k++] = c;
        }

        m_ok = m_raw[0] != ' ';
    }

    bool valid() const { return m_ok; }
    const char *raw() const { return m_raw; }

    u8 checksum() const {
        u8 sum = 0;
        for (unsigned i = 0; i < 11; ++i)
            sum = static_cast<u8>(((sum & 1) ? 0x80 : 0) + (sum >> 1) + static_cast<u8>(m_raw[i]));
        return sum;
    }

    bool operator==(const _83Name &other) const {
        for (unsigned i = 0; i < 11; ++i) {
            char a = m_raw[i];
            char b = other.m_raw[i];
            if (a >= 'a' && a <= 'z') a = static_cast<char>(a - 'a' + 'A');
            if (b >= 'a' && b <= 'z') b = static_cast<char>(b - 'a' + 'A');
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
            text[n++] = m_raw[i];
        }
        if (m_raw[8] != ' ') {
            text[n++] = '.';
            for (unsigned i = 8; i < 11; ++i) {
                if (m_raw[i] == ' ') break;
                text[n++] = m_raw[i];
            }
        }

        return String{text, n};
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
        for (unsigned i = 0; i < n; ++i) fresh[i] = s[i];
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
        if (!order || order > 19) return;

        const unsigned base = (order - 1) * 13;
        if (base + 13 > 255) return;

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