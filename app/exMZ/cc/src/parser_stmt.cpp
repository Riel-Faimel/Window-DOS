#include "parser.hpp"

namespace cc {

Stmt* Parser::parse_block() {
    expect("{");
    push_scope();

    BlockStmt* block = make<BlockStmt>();
    while (!op("}") && tok_.kind != Tok::Eof && !diag_.failed()) {
        Stmt* stmt = parse_statement();
        if (!stmt) break;
        if (block->count < 64) block->items[block->count++] = stmt;
    }

    expect("}");
    pop_scope();
    return block;
}

Stmt* Parser::parse_declaration() {
    Type* type = parse_declarator(parse_type());
    if (!type) return empty_stmt();

    char name[16];
    if (!accept_id(name, sizeof name)) { error("expected variable name"); return empty_stmt(); }
    if (type->is_void()) { error("variable cannot be void"); return empty_stmt(); }

    Variable* var = declare_local(name, type);

    Expr* init = nullptr;
    if (accept("=")) init = parse_expression();
    expect(";");

    return make<DeclStmt>(var, init);
}

Stmt* Parser::parse_statement() {
    if (diag_.failed()) return empty_stmt();

    if (op("{")) return parse_block();
    if (accept(";")) return empty_stmt();

    if (is("int") || is("char") || is("struct")) return parse_declaration();
    if (is("if")) return parse_if();
    if (is("for")) return parse_for();
    if (is("goto")) return parse_goto();
    if (is("return")) return parse_return();
    if (is("asm")) return parse_asm();

    if (tok_.kind == Tok::Id) {
        Token& next = peek();
        if (next.kind == Tok::Punct && next.text[0] == ':' && next.text[1] == '\0') {
            char name[16];
            copy_name(name, sizeof name, tok_.text);
            advance();
            advance();
            return make<LabelStmt>(name);
        }
    }

    return parse_simple();
}

Stmt* Parser::parse_if() {
    advance();
    expect("(");
    Expr* cond = parse_expression();
    expect(")");

    Stmt* then_branch = parse_statement();
    Stmt* else_branch = nullptr;

    if (is("else")) {
        advance();
        else_branch = parse_statement();
    }

    return make<IfStmt>(cond, then_branch, else_branch);
}

Stmt* Parser::parse_for() {
    advance();
    expect("(");
    push_scope();

    Stmt* init = nullptr;
    if (op(";")) {
        advance();
    } else if (is("int") || is("char") || is("struct")) {
        init = parse_declaration();
    } else {
        init = parse_simple();
    }

    Expr* cond = nullptr;
    if (!op(";")) cond = parse_expression();
    expect(";");

    Stmt* step = nullptr;
    if (!op(")")) step = parse_simple_no_semi();
    expect(")");

    Stmt* body = parse_statement();
    pop_scope();

    return make<ForStmt>(init, cond, step, body);
}

Stmt* Parser::parse_goto() {
    advance();

    char name[16];
    if (!accept_id(name, sizeof name)) { error("expected label name"); return empty_stmt(); }

    expect(";");
    return make<GotoStmt>(name);
}

Stmt* Parser::parse_return() {
    advance();

    Expr* value = nullptr;
    if (!op(";")) value = parse_expression();
    expect(";");

    if (function_ && function_->ret && function_->ret->is_void()) {
        if (value) error("void function cannot return a value");
    }

    if (value && value->type()->is_struct()) error("cannot return a struct");
    return make<ReturnStmt>(value);
}

Stmt* Parser::parse_asm() {
    const unsigned source_line = tok_.line;
    advance();
    expect("(");

    if (tok_.kind != Tok::Str) {
        error("expected inline asm string");
        return empty_stmt();
    }

    AsmStmt* stmt = make<AsmStmt>(tok_.literal, source_line);
    advance();

    expect(")");
    expect(";");
    return stmt;
}

Stmt* Parser::parse_simple() {
    Expr* lhs = parse_expression();
    if (!lhs) return empty_stmt();

    if (accept("=")) {
        if (!lhs->lvalue()) error("assignment to non-lvalue");
        Expr* rhs = parse_expression();

        if (lhs->type()->is_struct()) error("cannot assign to a struct");
        if (rhs && rhs->type()->is_struct()) error("cannot assign a struct");

        expect(";");
        return make<AssignStmt>(lhs, rhs);
    }

    expect(";");
    return make<ExprStmt>(lhs);
}

Stmt* Parser::parse_simple_no_semi() {
    Expr* lhs = parse_expression();
    if (!lhs) return empty_stmt();

    if (accept("=")) {
        if (!lhs->lvalue()) error("assignment to non-lvalue");
        Expr* rhs = parse_expression();

        if (lhs->type()->is_struct()) error("cannot assign to a struct");
        if (rhs && rhs->type()->is_struct()) error("cannot assign a struct");

        return make<AssignStmt>(lhs, rhs);
    }

    return make<ExprStmt>(lhs);
}

}
