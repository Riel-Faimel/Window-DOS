#ifndef __cc_util_hpp
#define __cc_util_hpp

namespace cc {

inline bool same(const char* a, const char* b) {
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}

inline void copy_name(char* out, unsigned cap, const char* in) {
    unsigned n = 0;
    for (; in[n] && n + 1 < cap; ++n) out[n] = in[n];
    out[n] = '\0';
}

inline unsigned align_up(unsigned value, unsigned align) {
    return align ? (value + align - 1u) / align * align : value;
}

inline unsigned min_u(unsigned a, unsigned b) { return a < b ? a : b; }

}

#endif
