#include "gen.hpp"

namespace cc {

Gen::Gen(Emitter& out, Diagnostics& diag, Symbols& symbols)
    : out_(out), diag_(diag), symbols_(symbols) {}

void Gen::program() {
    Function* main_fn = symbols_.find_function("main");
    if (!main_fn) {
        diag_.error("no main()");
        return;
    }

    Function* init_fn = symbols_.find_function("__cc_globals");
    if (init_fn) {
        char init_label[16];
        index_label(init_label, 'f', init_fn->index);
        out_.call(init_label);
    }

    char label[16];
    index_label(label, 'f', main_fn->index);
    out_.call(label);
    out_.emit8(0xCD);
    out_.emit8(0x20);

    for (unsigned i = 0; i < symbols_.function_count(); ++i)
        emit_function(symbols_.function(i));
}

void Gen::emit_function(Function* fn) {
    char entry[16];
    char exit[16];
    index_label(entry, 'f', fn->index);
    index_label(exit, 'e', fn->index);

    out_.define(entry);

    out_.emit8(0x55);                 // push ebp
    out_.emit8(0x89); out_.emit8(0xE5);  // mov ebp, esp
    out_.emit8(0x81); out_.emit8(0xEC);  // sub esp, frame
    out_.emit32(fn->frame_size);

    function_ = fn;
    if (fn->body) fn->body->emit(*this);

    out_.define(exit);
    out_.emit8(0x89); out_.emit8(0xEC);  // mov esp, ebp
    out_.emit8(0x5D);                 // pop ebp
    out_.emit8(0xC3);                 // ret

    function_ = nullptr;
}

const char* Gen::label(const char* tag) {
    char* out = labels_[label_count_ % 128];
    ++label_count_;

    unsigned n = 0;
    out[n++] = '@';
    for (unsigned i = 0; tag[i] && n + 1 < 12; ++i) out[n++] = tag[i];

    unsigned value = label_count_;
    char digits[8];
    unsigned count = 0;
    while (value) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count) out[n++] = digits[--count];
    out[n] = '\0';

    return out;
}

unsigned Gen::intern(const char* text) {
    for (unsigned i = 0; i < string_count_; ++i) {
        unsigned k = 0;
        while (text[k] && strings_[i][k] && text[k] == strings_[i][k]) ++k;
        if (text[k] == '\0' && strings_[i][k] == '\0') return i;
    }

    if (string_count_ >= 32) return 0;

    unsigned i = string_count_++;
    unsigned k = 0;
    for (; text[k] && k + 1 < sizeof strings_[0]; ++k) strings_[i][k] = text[k];
    strings_[i][k] = '\0';
    return i;
}

void Gen::add_string_ref(unsigned at, unsigned slot) {
    if (string_ref_count_ >= 64) return;
    string_refs_[string_ref_count_].at = at;
    string_refs_[string_ref_count_].slot = slot;
    ++string_ref_count_;
}

bool Gen::finish() {
    for (unsigned i = 0; i < string_count_; ++i) {
        string_offsets_[i] = out_.len();
        for (unsigned k = 0; strings_[i][k]; ++k)
            out_.emit8(static_cast<unsigned char>(strings_[i][k]));
        out_.emit8(0);
    }

    for (unsigned i = 0; i < string_ref_count_; ++i)
        out_.patch32(string_refs_[i].at,
                     0x400000u + string_offsets_[string_refs_[i].slot]);

    const char* missing = nullptr;
    if (!out_.resolve(0x400000u + out_.len(), &missing)) {
        if (out_.overflow()) diag_.error("code too large");
        else diag_.error("undefined label or function", missing);
        return false;
    }
    return !diag_.failed();
}

}
