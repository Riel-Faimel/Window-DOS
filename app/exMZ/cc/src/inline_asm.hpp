#ifndef __cc_inline_asm_hpp
#define __cc_inline_asm_hpp

#include "diagnostics.hpp"
#include "emitter.hpp"

namespace cc {

/** Intel-syntax assembler for `asm("...")` statements.  The instruction set
 *  follows app/exCOM/app/asm.cpp and adds register/memory moves so wrappers
 *  can load their parameters:
 *
 *    nop, ret, int3, int imm8
 *    mov reg,imm32 | mov reg,reg | mov reg,[base+disp] | mov [base+disp],reg
 *    xor reg,reg, inc/dec reg
 *    add/sub/and/or/cmp reg,imm32
 *    push imm32, pop reg
 *
 *  Memory operands are [reg], [reg+disp], [disp]; default Intel syntax.
 *  Instructions are newline separated; ';' starts a comment. */
class InlineAsm {
public:
    InlineAsm(Emitter& out, Diagnostics& diag, unsigned line);
    bool assemble(const char* text);

private:
    enum class Kind : unsigned { Reg, Imm, Mem };

    struct Operand {
        Kind kind = Kind::Reg;
        int reg = 0;
        unsigned imm = 0;
        int base = -1;
        int disp = 0;
    };

    bool emit8(unsigned value);
    bool emit32(unsigned value);
    void fail(const char* message);

    void skip_space();
    void skip_line();
    bool word(char* out, unsigned cap);
    int reg();
    bool try_number(unsigned& value);
    bool number(unsigned& value);
    bool comma();
    bool end_line();
    bool operand(Operand& out);
    void modrm(unsigned reg_field, const Operand& rm);
    bool mov_instruction();
    bool alu(unsigned group);
    bool instruction();

    Emitter& out_;
    Diagnostics& diag_;
    unsigned base_line_;
    unsigned line_;
    const char* at_ = nullptr;
    bool failed_ = false;
};

}

#endif
