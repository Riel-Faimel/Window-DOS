#ifndef __cc_gen_hpp
#define __cc_gen_hpp

#include "ast_stmt.hpp"
#include "diagnostics.hpp"
#include "emitter.hpp"
#include "symbol.hpp"

namespace cc {

/** Builds a label like "@f3" / "@e7" from a prefix and an index. */
inline void index_label(char* out, char prefix, unsigned index) {
    unsigned n = 0;
    out[n++] = '@';
    out[n++] = prefix;

    char digits[8];
    unsigned count = 0;
    if (!index) digits[count++] = '0';
    while (index) {
        digits[count++] = static_cast<char>('0' + index % 10);
        index /= 10;
    }
    while (count) out[n++] = digits[--count];
    out[n] = '\0';
}

class Gen {
public:
    Gen(Emitter& out, Diagnostics& diag, Symbols& symbols);

    void program();
    bool finish();

    Emitter& out() { return out_; }
    Diagnostics& diag() { return diag_; }
    Symbols& symbols() { return symbols_; }
    Function* function() const { return function_; }

    const char* label(const char* tag);

    unsigned intern(const char* text);
    void add_string_ref(unsigned at, unsigned slot);

private:
    struct StringRef {
        unsigned at = 0;
        unsigned slot = 0;
    };

    void emit_function(Function* fn);

    Emitter& out_;
    Diagnostics& diag_;
    Symbols& symbols_;
    Function* function_ = nullptr;

    char labels_[128][16] = {};
    unsigned label_count_ = 0;

    char strings_[32][200] = {};
    unsigned string_count_ = 0;
    unsigned string_offsets_[32] = {};
    StringRef string_refs_[64] = {};
    unsigned string_ref_count_ = 0;
};

}

#endif
