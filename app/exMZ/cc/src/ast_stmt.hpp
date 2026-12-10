#ifndef __cc_ast_stmt_hpp
#define __cc_ast_stmt_hpp

#include "ast_expr.hpp"

namespace cc {

struct Stmt {
    virtual ~Stmt() = default;
    virtual void emit(Gen& out) const = 0;
};

struct EmptyStmt : Stmt {
    void emit(Gen& out) const override;
};

struct BlockStmt : Stmt {
    Stmt* items[64] = {};
    unsigned count = 0;
    void emit(Gen& out) const override;
};

struct DeclStmt : Stmt {
    Variable* var;
    Expr* init;

    explicit DeclStmt(Variable* v, Expr* i = nullptr): var(v), init(i) {}
    void emit(Gen& out) const override;
};

struct AssignStmt : Stmt {
    Expr* target;
    Expr* value;
    AssignStmt(Expr* t, Expr* v): target(t), value(v) {}
    void emit(Gen& out) const override;
};

struct ExprStmt : Stmt {
    Expr* expr;
    explicit ExprStmt(Expr* e): expr(e) {}
    void emit(Gen& out) const override;
};

struct IfStmt : Stmt {
    Expr* cond;
    Stmt* then_branch;
    Stmt* else_branch;
    IfStmt(Expr* c, Stmt* t, Stmt* e): cond(c), then_branch(t), else_branch(e) {}
    void emit(Gen& out) const override;
};

struct ForStmt : Stmt {
    Stmt* init;
    Expr* cond;
    Stmt* step;
    Stmt* body;
    ForStmt(Stmt* i, Expr* c, Stmt* s, Stmt* b)
        : init(i), cond(c), step(s), body(b) {}
    void emit(Gen& out) const override;
};

struct GotoStmt : Stmt {
    char label[16] = {};
    explicit GotoStmt(const char* name) { copy_name(label, sizeof label, name); }
    void emit(Gen& out) const override;
};

struct LabelStmt : Stmt {
    char label[16] = {};
    explicit LabelStmt(const char* name) { copy_name(label, sizeof label, name); }
    void emit(Gen& out) const override;
};

struct ReturnStmt : Stmt {
    Expr* value;
    explicit ReturnStmt(Expr* v): value(v) {}
    void emit(Gen& out) const override;
};

struct AsmStmt : Stmt {
    char text[256] = {};
    unsigned line = 0;

    AsmStmt(const char* code, unsigned source_line) {
        copy_name(text, sizeof text, code);
        line = source_line;
    }
    void emit(Gen& out) const override;
};

}

#endif
