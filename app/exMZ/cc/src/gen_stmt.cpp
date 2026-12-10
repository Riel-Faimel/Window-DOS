#include "gen.hpp"
#include "inline_asm.hpp"

namespace cc {

void EmptyStmt::emit(Gen&) const {}

void DeclStmt::emit(Gen& gen) const {
    if (!init) return;

    init->emit(gen);
    gen.out().emit8(0x50);                 // push value

    VarExpr target(var->type, var);
    target.address(gen);
    gen.out().emit8(0x59);                 // pop ecx

    if (var->type->kind() == Type::Char) {
        gen.out().emit8(0x88); gen.out().emit8(0x08);
    } else {
        gen.out().emit8(0x89); gen.out().emit8(0x08);
    }
}

void BlockStmt::emit(Gen& gen) const {
    for (unsigned i = 0; i < count; ++i)
        if (items[i]) items[i]->emit(gen);
}

void AssignStmt::emit(Gen& gen) const {
    value->emit(gen);
    gen.out().emit8(0x50);                 // push eax
    target->address(gen);
    gen.out().emit8(0x59);                 // pop ecx

    if (target->type()->kind() == Type::Char) {
        gen.out().emit8(0x88); gen.out().emit8(0x08);   // mov [eax], cl
    } else {
        gen.out().emit8(0x89); gen.out().emit8(0x08);   // mov [eax], ecx
    }
}

void ExprStmt::emit(Gen& gen) const {
    if (expr) expr->emit(gen);
}

void IfStmt::emit(Gen& gen) const {
    const char* else_label = gen.label("E");
    const char* end_label = gen.label("X");

    cond->emit(gen);
    gen.out().emit8(0x85); gen.out().emit8(0xC0);   // test eax, eax
    gen.out().jump_if_zero(else_label);

    then_branch->emit(gen);

    if (else_branch) {
        gen.out().jump(end_label);
        gen.out().define(else_label);
        else_branch->emit(gen);
        gen.out().define(end_label);
    } else {
        gen.out().define(else_label);
    }
}

void ForStmt::emit(Gen& gen) const {
    const char* top = gen.label("C");
    const char* end = gen.label("D");

    if (init) init->emit(gen);

    gen.out().define(top);
    if (cond) {
        cond->emit(gen);
        gen.out().emit8(0x85); gen.out().emit8(0xC0);   // test eax, eax
        gen.out().jump_if_zero(end);
    }

    if (body) body->emit(gen);
    if (step) step->emit(gen);

    gen.out().jump(top);
    gen.out().define(end);
}

void GotoStmt::emit(Gen& gen) const {
    gen.out().jump(label);
}

void LabelStmt::emit(Gen& gen) const {
    gen.out().define(label);
}

void ReturnStmt::emit(Gen& gen) const {
    if (value) value->emit(gen);

    Function* fn = gen.function();
    if (!fn) {
        gen.diag().error("return outside of a function");
        return;
    }

    char target[16];
    index_label(target, 'e', fn->index);
    gen.out().jump(target);
}

void AsmStmt::emit(Gen& gen) const {
    InlineAsm assembler(gen.out(), gen.diag(), line);
    assembler.assemble(text);
}

}
