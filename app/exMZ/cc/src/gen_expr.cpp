#include "gen.hpp"

namespace cc {

namespace {

void append_text(char* out, unsigned cap, unsigned& used, const char* text) {
    for (unsigned i = 0; text[i] && used + 1 < cap; ++i) out[used++] = text[i];
    out[used] = '\0';
}

void append_uint(char* out, unsigned cap, unsigned& used, unsigned value) {
    char digits[8];
    unsigned count = 0;
    if (!value) digits[count++] = '0';
    while (value) { digits[count++] = static_cast<char>('0' + value % 10); value /= 10; }
    while (count && used + 1 < cap) out[used++] = digits[--count];
    out[used] = '\0';
}

void load_from_eax(Gen& gen, Type* type) {
    if (type->kind() == Type::Char) {
        gen.out().emit8(0x0F);
        gen.out().emit8(0xB6);
        gen.out().emit8(0x00);
    } else {
        gen.out().emit8(0x8B);
        gen.out().emit8(0x00);
    }
}

}

void NumberExpr::emit(Gen& gen) const {
    gen.out().emit8(0xB8);
    gen.out().emit32(value);
}

void VarExpr::address(Gen& gen) const {
    if (var->storage == Storage::Global) {
        gen.out().emit8(0xB8);
        gen.out().absolute(var->offset);
        return;
    }

    unsigned disp = 0;
    if (var->storage == Storage::Local) disp = 0u - var->offset;
    else disp = 8u + var->offset * 4u;

    gen.out().emit8(0x8D);
    gen.out().emit8(0x85);
    gen.out().emit32(disp);
}

void VarExpr::emit(Gen& gen) const {
    address(gen);
    load_from_eax(gen, type_);
}

void FieldExpr::address(Gen& gen) const {
    base->address(gen);
    if (field->offset) {
        gen.out().emit8(0x05);
        gen.out().emit32(field->offset);
    }
}

void FieldExpr::emit(Gen& gen) const {
    address(gen);
    load_from_eax(gen, type_);
}

void StringExpr::emit(Gen& gen) const {
    const unsigned slot = gen.intern(text);
    gen.out().emit8(0xB8);
    const unsigned at = gen.out().here();
    gen.out().emit32(0);
    gen.add_string_ref(at, slot);
}

void AddressExpr::emit(Gen& gen) const {
    operand->address(gen);
}

void DerefExpr::address(Gen& gen) const {
    operand->emit(gen);
}

void DerefExpr::emit(Gen& gen) const {
    address(gen);
    load_from_eax(gen, type_);
}

void IndexExpr::address(Gen& gen) const {
    base->emit(gen);
    gen.out().emit8(0x50);                 // push base

    index->emit(gen);
    if (element_size > 1) {
        gen.out().emit8(0x69);             // imul eax, eax, element_size
        gen.out().emit8(0xC0);
        gen.out().emit32(element_size);
    }

    gen.out().emit8(0x59);                 // pop ecx (base)
    gen.out().emit8(0x01); gen.out().emit8(0xC8);   // add eax, ecx
}

void IndexExpr::emit(Gen& gen) const {
    address(gen);
    load_from_eax(gen, type_);
}

void CallExpr::emit(Gen& gen) const {
    Function* fn = gen.symbols().find_function(name);
    if (!fn) {
        gen.diag().error("unknown function", name);
        return;
    }

    if (fn->param_count != count) {
        char message[64];
        unsigned used = 0;
        append_text(message, sizeof message, used, "wrong argument count for '");
        append_text(message, sizeof message, used, name);
        append_text(message, sizeof message, used, "': expected ");
        append_uint(message, sizeof message, used, fn->param_count);
        append_text(message, sizeof message, used, ", got ");
        append_uint(message, sizeof message, used, count);
        gen.diag().error(message);
        return;
    }

    for (unsigned i = count; i > 0; --i) {
        args[i - 1]->emit(gen);
        gen.out().emit8(0x50);           // push eax
    }

    char target[16];
    index_label(target, 'f', fn->index);
    gen.out().call(target);

    if (count) {
        gen.out().emit8(0x83);           // add esp, imm8
        gen.out().emit8(0xC4);
        gen.out().emit8(count * 4u);
    }
}

void UnaryExpr::emit(Gen& gen) const {
    operand->emit(gen);
    gen.out().emit8(0xF7);
    gen.out().emit8(0xD8);               // neg eax
}

void BinaryExpr::emit(Gen& gen) const {
    lhs->emit(gen);
    gen.out().emit8(0x50);               // push eax

    rhs->emit(gen);
    gen.out().emit8(0x59);               // pop ecx

    if (stride > 1) {
        gen.out().emit8(0x69);           // imul eax, eax, stride
        gen.out().emit8(0xC0);
        gen.out().emit32(stride);
    }

    if (op[0] == '+' && op[1] == '\0') {
        gen.out().emit8(0x01); gen.out().emit8(0xC8);
    } else if (op[0] == '-' && op[1] == '\0') {
        gen.out().emit8(0x29); gen.out().emit8(0xC1);
        gen.out().emit8(0x89); gen.out().emit8(0xC8);
    } else if (op[0] == '*' && op[1] == '\0') {
        gen.out().emit8(0x0F); gen.out().emit8(0xAF); gen.out().emit8(0xC1);
    } else if (op[0] == '/' && op[1] == '\0') {
        gen.out().emit8(0x91);
        gen.out().emit8(0x99);
        gen.out().emit8(0xF7); gen.out().emit8(0xF9);
    } else if (op[0] == '%' && op[1] == '\0') {
        gen.out().emit8(0x91);
        gen.out().emit8(0x99);
        gen.out().emit8(0xF7); gen.out().emit8(0xF9);
        gen.out().emit8(0x89); gen.out().emit8(0xD0);
    } else {
        gen.out().emit8(0x39); gen.out().emit8(0xC1);   // cmp ecx, eax

        unsigned cc = 0;
        if (op[0] == '=') cc = 0x94;
        else if (op[0] == '!') cc = 0x95;
        else if (op[0] == '<' && op[1] == '=') cc = 0x9E;
        else if (op[0] == '<') cc = 0x9C;
        else if (op[0] == '>' && op[1] == '=') cc = 0x9D;
        else cc = 0x9F;

        gen.out().emit8(0x0F); gen.out().emit8(cc); gen.out().emit8(0xC0);
        gen.out().emit8(0x0F); gen.out().emit8(0xB6); gen.out().emit8(0xC0);
    }
}

}
