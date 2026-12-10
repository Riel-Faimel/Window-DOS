#include "emitter.hpp"

namespace cc {

Emitter::Emitter(unsigned char* buffer, unsigned capacity)
    : buffer_(buffer), capacity_(capacity) {}

void Emitter::emit8(unsigned value) {
    if (len_ < capacity_) buffer_[len_] = static_cast<unsigned char>(value);
    else overflow_ = true;
    ++len_;
}

void Emitter::emit32(unsigned value) {
    emit8(value);
    emit8(value >> 8);
    emit8(value >> 16);
    emit8(value >> 24);
}

void Emitter::patch32(unsigned at, unsigned value) {
    if (at + 4 > capacity_) return;
    buffer_[at] = static_cast<unsigned char>(value);
    buffer_[at + 1] = static_cast<unsigned char>(value >> 8);
    buffer_[at + 2] = static_cast<unsigned char>(value >> 16);
    buffer_[at + 3] = static_cast<unsigned char>(value >> 24);
}

Emitter::Label* Emitter::find_label(const char* name, bool create) {
    for (unsigned i = 0; i < label_count_; ++i) {
        bool match = true;
        for (unsigned k = 0; name[k] || labels_[i].name[k]; ++k) {
            if (name[k] != labels_[i].name[k]) { match = false; break; }
        }
        if (match) return &labels_[i];
    }

    if (!create || label_count_ >= 256) return nullptr;

    Label* label = &labels_[label_count_++];
    unsigned n = 0;
    for (; name[n] && n + 1 < sizeof label->name; ++n) label->name[n] = name[n];
    label->name[n] = '\0';
    return label;
}

void Emitter::define(const char* label) {
    Label* found = find_label(label, true);
    if (found) {
        found->pos = len_;
        found->defined = true;
    }
}

void Emitter::emit_rel(const char* label, unsigned opcode, unsigned opcode2) {
    if (opcode2) {
        emit8(opcode);
        emit8(opcode2);
    } else {
        emit8(opcode);
    }

    const unsigned at = len_;
    emit32(0);

    if (fix_count_ >= 256) return;
    Fix* fix = &fixes_[fix_count_++];
    fix->at = at;
    unsigned n = 0;
    for (; label[n] && n + 1 < sizeof fix->name; ++n) fix->name[n] = label[n];
    fix->name[n] = '\0';
}

void Emitter::jump(const char* label) {
    emit_rel(label, 0xE9);
}

void Emitter::jump_if_zero(const char* label) {
    emit_rel(label, 0x0F, 0x84);
}

void Emitter::call(const char* label) {
    emit_rel(label, 0xE8);
}

void Emitter::absolute(unsigned offset) {
    const unsigned at = len_;
    emit32(0);

    if (abs_count_ >= 512) return;
    abs_[abs_count_].at = at;
    abs_[abs_count_].offset = offset;
    ++abs_count_;
}

bool Emitter::resolve(unsigned image_base, const char** missing) {
    for (unsigned i = 0; i < fix_count_; ++i) {
        Label* label = find_label(fixes_[i].name, false);
        if (!label || !label->defined) {
            if (missing) *missing = fixes_[i].name;
            return false;
        }
        patch32(fixes_[i].at, label->pos - fixes_[i].at - 4u);
    }

    for (unsigned i = 0; i < abs_count_; ++i)
        patch32(abs_[i].at, image_base + abs_[i].offset);

    return !overflow_;
}

}
