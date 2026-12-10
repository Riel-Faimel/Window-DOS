#ifndef __cc_emitter_hpp
#define __cc_emitter_hpp

namespace cc {

class Emitter {
public:
    Emitter(unsigned char* buffer, unsigned capacity);

    unsigned len() const { return len_; }
    bool overflow() const { return overflow_; }

    void emit8(unsigned value);
    void emit32(unsigned value);
    unsigned here() const { return len_; }
    void patch32(unsigned at, unsigned value);

    void define(const char* label);
    void jump(const char* label);
    void jump_if_zero(const char* label);
    void call(const char* label);

    /** Emits a placeholder u32 holding (image_base + offset) at resolve(). */
    void absolute(unsigned offset);

    bool resolve(unsigned image_base, const char** missing);

private:
    struct Label {
        char name[16] = {};
        unsigned pos = 0;
        bool defined = false;
    };

    struct Fix {
        unsigned at = 0;
        char name[16] = {};
    };

    struct AbsFix {
        unsigned at = 0;
        unsigned offset = 0;
    };

    unsigned char* buffer_;
    unsigned capacity_;
    unsigned len_ = 0;
    bool overflow_ = false;

    Label labels_[256] = {};
    unsigned label_count_ = 0;
    Fix fixes_[256] = {};
    unsigned fix_count_ = 0;
    AbsFix abs_[512] = {};
    unsigned abs_count_ = 0;

    Label* find_label(const char* name, bool create);
    void emit_rel(const char* label, unsigned opcode, unsigned opcode2 = 0);
};

}

#endif
