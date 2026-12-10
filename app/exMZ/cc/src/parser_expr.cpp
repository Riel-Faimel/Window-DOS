#include "parser.hpp"

namespace cc {

namespace {

bool is_scalar(const Expr* expr) {
    return expr && expr->type() && expr->type()->is_scalar();
}

bool is_pointer(const Expr* expr) {
    return expr && expr->type() && expr->type()->is_pointer();
}

Type* pointer_base(const Expr* expr) {
    return static_cast<PointerType*>(expr->type())->base();
}

}

Expr* Parser::parse_expression() {
    Expr* lhs = parse_add();
    if (!lhs) return int_literal(0);

    while (op("==") || op("!=") || op("<") || op("<=") || op(">") || op(">=")) {
        char which[3] = {tok_.text[0], tok_.text[1], '\0'};
        advance();

        Expr* rhs = parse_add();
        if (!is_scalar(lhs) || !is_scalar(rhs)) { error("non-scalar in comparison"); break; }

        lhs = make<BinaryExpr>(types_.int_type(), which, lhs, rhs);
    }

    return lhs;
}

Expr* Parser::parse_add() {
    Expr* lhs = parse_mul();
    if (!lhs) return int_literal(0);

    while (op("+") || op("-")) {
        const char which = tok_.text[0];
        advance();

        Expr* rhs = parse_mul();
        char text[2] = {which, '\0'};

        if (is_pointer(lhs) || is_pointer(rhs)) {
            if (is_pointer(lhs) && !is_pointer(rhs) && is_scalar(rhs)) {
                Type* base = pointer_base(lhs);
                if (base->is_void()) { error("void* arithmetic"); break; }
                lhs = make<BinaryExpr>(lhs->type(), text, lhs, rhs, base->size());
                continue;
            }
            error("unsupported pointer arithmetic");
            break;
        }

        if (!is_scalar(lhs) || !is_scalar(rhs)) { error("non-scalar in expression"); break; }
        lhs = make<BinaryExpr>(types_.int_type(), text, lhs, rhs);
    }

    return lhs;
}

Expr* Parser::parse_mul() {
    Expr* lhs = parse_unary();
    if (!lhs) return int_literal(0);

    while (op("*") || op("/") || op("%")) {
        const char which = tok_.text[0];
        advance();

        Expr* rhs = parse_unary();
        if (!is_scalar(lhs) || !is_scalar(rhs) || is_pointer(lhs) || is_pointer(rhs)) {
            error("bad operands in arithmetic");
            break;
        }

        char text[2] = {which, '\0'};
        lhs = make<BinaryExpr>(types_.int_type(), text, lhs, rhs);
    }

    return lhs;
}

Expr* Parser::parse_unary() {
    if (accept("-")) {
        Expr* operand = parse_unary();
        if (!is_scalar(operand)) { error("non-scalar in expression"); return int_literal(0); }
        return make<UnaryExpr>(types_.int_type(), '-', operand);
    }
    if (accept("+")) return parse_unary();

    if (accept("&")) {
        Expr* operand = parse_unary();
        if (!operand || !operand->lvalue()) { error("'&' needs an lvalue"); return int_literal(0); }
        return make<AddressExpr>(types_.pointer_to(operand->type()), operand);
    }

    if (accept("*")) {
        Expr* operand = parse_unary();
        if (!is_pointer(operand)) { error("'*' needs a pointer"); return int_literal(0); }

        Type* base = pointer_base(operand);
        if (base->is_void()) { error("cannot dereference void*"); return int_literal(0); }
        return make<DerefExpr>(base, operand);
    }

    return parse_postfix();
}

Expr* Parser::parse_postfix() {
    Expr* expr = parse_primary();
    if (!expr) return int_literal(0);

    for (;;) {
        if (accept(".")) {
            if (tok_.kind != Tok::Id) { error("expected field name"); break; }

            char name[16];
            copy_name(name, sizeof name, tok_.text);
            advance();

            if (!expr->type()->is_struct()) { error("'.' on non-struct value"); break; }

            StructType* type = static_cast<StructType*>(expr->type());
            StructType::Field* field = type->find(name);
            if (!field) { error("unknown struct field"); break; }

            expr = make<FieldExpr>(field->type, expr, field);
            continue;
        }

        if (accept("[")) {
            Expr* index = parse_expression();
            expect("]");

            if (!is_pointer(expr)) { error("subscript on non-pointer"); break; }
            Type* element = pointer_base(expr);
            if (element->is_void() || element->is_struct()) {
                error("unsupported pointer element type");
                break;
            }

            expr = make<IndexExpr>(element, expr, index, element->size());
            continue;
        }

        if (accept("->")) {
            if (tok_.kind != Tok::Id) { error("expected field name"); break; }

            char name[16];
            copy_name(name, sizeof name, tok_.text);
            advance();

            if (!is_pointer(expr)) { error("'->' on non-pointer"); break; }
            Type* base = pointer_base(expr);
            if (!base->is_struct()) { error("'->' on non-struct pointer"); break; }

            StructType* type = static_cast<StructType*>(base);
            StructType::Field* field = type->find(name);
            if (!field) { error("unknown struct field"); break; }

            Expr* deref = make<DerefExpr>(base, expr);
            expr = make<FieldExpr>(field->type, deref, field);
            continue;
        }

        break;
    }

    return expr;
}

Expr* Parser::parse_call(const char* name) {
    advance();

    CallExpr* call = make<CallExpr>(types_.int_type(), name);

    if (!op(")")) {
        for (;;) {
            Expr* arg = parse_expression();
            if (arg && (arg->type()->is_struct() || arg->type()->is_void())) {
                error("bad argument type");
            }
            if (call->count >= 8) { error("too many arguments"); break; }
            call->args[call->count++] = arg;

            if (accept(",")) continue;
            break;
        }
    }

    expect(")");
    return call;
}

Expr* Parser::parse_primary() {
    if (tok_.kind == Tok::Num) {
        const unsigned value = tok_.num;
        advance();
        return int_literal(value);
    }

    if (tok_.kind == Tok::Char) {
        const unsigned value = tok_.num;
        advance();
        return make<NumberExpr>(types_.char_type(), value);
    }

    if (tok_.kind == Tok::Str) {
        StringExpr* text = make<StringExpr>(types_.pointer_to(types_.char_type()), tok_.literal);
        advance();
        return text;
    }

    if (accept("(")) {
        Expr* expr = parse_expression();
        expect(")");
        return expr;
    }

    if (tok_.kind == Tok::Id) {
        char name[16];
        copy_name(name, sizeof name, tok_.text);
        advance();

        if (op("(")) {
            if (lookup_var(name)) { error("called object is not a function"); return int_literal(0); }
            return parse_call(name);
        }

        Variable* var = lookup_var(name);
        if (!var) { error("unknown variable"); return int_literal(0); }
        return make<VarExpr>(var->type, var);
    }

    error("expected expression");
    return int_literal(0);
}

}
