#ifndef __cc_parser_hpp
#define __cc_parser_hpp

#include "arena.hpp"
#include "ast_stmt.hpp"
#include "diagnostics.hpp"
#include "lexer.hpp"
#include "symbol.hpp"
#include "types.hpp"

namespace cc {

class Parser {
public:
    Parser(const char* source, Arena& arena, Diagnostics& diag);

    void parse();
    Symbols& symbols() { return symbols_; }
    TypeSystem& types() { return types_; }

private:
    Lexer lexer_;
    Token tok_;
    Token ahead_;
    bool have_ahead_ = false;

    Arena& arena_;
    Diagnostics& diag_;
    TypeSystem types_;
    Symbols symbols_;

    Scope scopes_[16];
    unsigned depth_ = 0;
    Function* function_ = nullptr;
    unsigned frame_ = 0;
    Function* init_function_ = nullptr;
    BlockStmt* init_body_ = nullptr;

    void advance();
    Token& peek();
    bool is(const char* text) const;
    bool op(const char* text) const;
    bool accept(const char* text);
    bool accept_id(char* out, unsigned cap);
    void expect(const char* text);
    void error(const char* message);
    unsigned line() const { return tok_.line; }

    Type* parse_type();
    Type* parse_declarator(Type* base);
     void parse_program();
    void parse_struct();
    void parse_function(Type* ret, const char* name);
    void parse_params(Function* fn);

    Variable* lookup_var(const char* name) const;
    void push_scope();
    void pop_scope();
    Variable* declare_local(const char* name, Type* type);
    void add_global_init(Variable* var, Expr* expr);

     Stmt* parse_statement();
    Stmt* parse_block();
    Stmt* parse_declaration();
    Stmt* parse_if();
    Stmt* parse_for();
    Stmt* parse_goto();
    Stmt* parse_return();
    Stmt* parse_asm();
    Stmt* parse_simple();
    Stmt* parse_simple_no_semi();

    Expr* parse_expression();
    Expr* parse_add();
    Expr* parse_mul();
    Expr* parse_unary();
    Expr* parse_postfix();
    Expr* parse_primary();
    Expr* parse_call(const char* name);

    template <class T, class... Args>
    T* make(Args... args) { return arena_.make<T>(args...); }

    Stmt* empty_stmt();
    Expr* int_literal(unsigned value);
};

}

#endif
