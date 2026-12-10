#ifndef __cc_include_hpp
#define __cc_include_hpp

#include "diagnostics.hpp"

namespace cc {

/** Expands `#include "..."` / `#include <...>` before parsing.
 *
 * Lookup order: the directory of the including file, B:\INCLUDE, then
 * B:\SYSTEM\INCLUDE.  A file is included at most once per compile, so
 * header-only libraries need no guards.  Other directives are ignored. */
class IncludeExpander {
public:
    explicit IncludeExpander(Diagnostics& diag);

    bool expand(const char* path, const char* text, unsigned length,
                char* out, unsigned capacity, unsigned& out_length);

private:
    bool expand_file(const char* path, const char* text, unsigned length,
                     unsigned depth);
    bool directive(const char* from, const char* text, unsigned length,
                   unsigned depth);
    bool read_file(const char* path, char* buffer, unsigned capacity,
                   unsigned& length);
    bool seen(const char* path) const;
    void mark_seen(const char* path);
    void append(const char* data, unsigned length);
    void append(char c);

    Diagnostics& diag_;
    char* out_ = nullptr;
    unsigned capacity_ = 0;
    unsigned used_ = 0;

    static char files_[9][60000];
    char seen_[32][96] = {};
    unsigned seen_count_ = 0;
};

}

#endif
