#ifndef __cc_ast_expr_hpp
#define __cc_ast_expr_hpp

#include "symbol.hpp"
#include "types.hpp"

namespace cc {

class Gen;

struct Expr {
    explicit Expr(Type* type): type_(type) {}
    virtual ~Expr() = default;

    Type* type() const { return type_; }

    virtual void emit(Gen& out) const = 0;
    virtual void address(Gen& out) const { (void)out; }
    virtual bool lvalue() const { return false; }

protected:
    Type* type_;
};

struct NumberExpr : Expr {
    unsigned value;
    NumberExpr(Type* type, unsigned v): Expr(type), value(v) {}
    void emit(Gen& out) const override;
};

struct VarExpr : Expr {
    Variable* var;
    VarExpr(Type* type, Variable* v): Expr(type), var(v) {}
    void emit(Gen& out) const override;
    void address(Gen& out) const override;
    bool lvalue() const override { return true; }
};

struct FieldExpr : Expr {
    Expr* base;
    StructType::Field* field;
    FieldExpr(Type* type, Expr* base_expr, StructType::Field* f)
        : Expr(type), base(base_expr), field(f) {}
    void emit(Gen& out) const override;
    void address(Gen& out) const override;
    bool lvalue() const override { return true; }
};

struct StringExpr : Expr {
    char text[200] = {};

    StringExpr(Type* type, const char* value): Expr(type) {
        copy_name(text, sizeof text, value);
    }
    void emit(Gen& out) const override;
};

struct AddressExpr : Expr {
    Expr* operand;
    AddressExpr(Type* type, Expr* e): Expr(type), operand(e) {}
    void emit(Gen& out) const override;
};

struct DerefExpr : Expr {
    Expr* operand;
    DerefExpr(Type* type, Expr* e): Expr(type), operand(e) {}
    void emit(Gen& out) const override;
    void address(Gen& out) const override;
    bool lvalue() const override { return true; }
};

struct IndexExpr : Expr {
    Expr* base;
    Expr* index;
    unsigned element_size;

    IndexExpr(Type* type, Expr* b, Expr* i, unsigned size)
        : Expr(type), base(b), index(i), element_size(size) {}
    void emit(Gen& out) const override;
    void address(Gen& out) const override;
    bool lvalue() const override { return true; }
};

struct CallExpr : Expr {
    char name[16] = {};
    Expr* args[8] = {};
    unsigned count = 0;

    CallExpr(Type* type, const char* fn): Expr(type) { copy_name(name, sizeof name, fn); }
    void emit(Gen& out) const override;
};

struct UnaryExpr : Expr {
    char op;
    Expr* operand;
    UnaryExpr(Type* type, char o, Expr* e): Expr(type), op(o), operand(e) {}
    void emit(Gen& out) const override;
};

struct BinaryExpr : Expr {
    char op[3] = {};
    Expr* lhs;
    Expr* rhs;
    unsigned stride;

    BinaryExpr(Type* type, const char* o, Expr* l, Expr* r, unsigned scale = 0)
        : Expr(type), lhs(l), rhs(r), stride(scale) {
        op[0] = o[0];
        op[1] = o[1];
        op[2] = '\0';
    }
    void emit(Gen& out) const override;
};

}

#endif
