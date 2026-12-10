#include "parser.hpp"

namespace cc {

Parser::Parser(const char* source, Arena& arena, Diagnostics& diag)
    : lexer_(source), arena_(arena), diag_(diag), symbols_(arena) {}

void Parser::advance() {
    if (have_ahead_) {
        tok_ = ahead_;
        have_ahead_ = false;
    } else {
        lexer_.next(tok_);
    }
}

Token& Parser::peek() {
    if (!have_ahead_) {
        lexer_.next(ahead_);
        have_ahead_ = true;
    }
    return ahead_;
}

bool Parser::is(const char* text) const {
    return tok_.kind == Tok::Id && same(tok_.text, text);
}

bool Parser::op(const char* text) const {
    return tok_.kind == Tok::Punct && same(tok_.text, text);
}

bool Parser::accept(const char* text) {
    if (!op(text) && !is(text)) return false;
    advance();
    return true;
}

bool Parser::accept_id(char* out, unsigned cap) {
    if (tok_.kind != Tok::Id) return false;
    copy_name(out, cap, tok_.text);
    advance();
    return true;
}

void Parser::expect(const char* text) {
    if (accept(text)) return;
    error("expected token");
}

void Parser::error(const char* message) {
    diag_.error(line(), message, tok_.text);
}

Stmt* Parser::empty_stmt() {
    return make<EmptyStmt>();
}

Expr* Parser::int_literal(unsigned value) {
    return make<NumberExpr>(types_.int_type(), value);
}

void Parser::push_scope() {
    if (depth_ < 16) scopes_[depth_++].reset();
}

void Parser::pop_scope() {
    if (depth_) --depth_;
}

Variable* Parser::lookup_var(const char* name) const {
    for (unsigned i = depth_; i > 0; --i) {
        Variable* var = scopes_[i - 1].lookup(name);
        if (var) return var;
    }
    return symbols_.find_global(name);
}

Variable* Parser::declare_local(const char* name, Type* type) {
    if (!type) return nullptr;

    Variable* var = make<Variable>();
    if (!var) return nullptr;

    copy_name(var->name, sizeof var->name, name);
    var->type = type;
    var->storage = Storage::Local;

    const unsigned align = type->align() > 4 ? 4 : type->align();
    const unsigned size = (type->size() + 3u) & ~3u;

    frame_ = align_up(frame_, align);
    frame_ += size;
    var->offset = frame_;

    if (!scopes_[depth_ - 1].bind(var)) error("duplicate local variable");
    return var;
}

Type* Parser::parse_type() {
    if (is("int")) { advance(); return types_.int_type(); }
    if (is("char")) { advance(); return types_.char_type(); }
    if (is("void")) { advance(); return types_.void_type(); }

    if (is("struct")) {
        advance();
        if (tok_.kind != Tok::Id) { error("expected struct name"); return types_.int_type(); }

        StructType* type = types_.find_struct(tok_.text);
        if (!type) error("unknown struct");
        advance();
        if (!type) return types_.int_type();
        return type;
    }

    error("expected type");
    return types_.int_type();
}

Type* Parser::parse_declarator(Type* base) {
    while (accept("*")) base = types_.pointer_to(base);
    return base;
}

void Parser::parse() {
    advance();
    parse_program();
}

void Parser::parse_program() {
    while (tok_.kind != Tok::Eof && !diag_.failed()) {
        if (is("struct")) { parse_struct(); continue; }

        Type* type = parse_declarator(parse_type());
        if (!type) break;

        char name[16];
        if (!accept_id(name, sizeof name)) {
            error("expected name");
            break;
        }

        if (op("(")) {
            parse_function(type, name);
            continue;
        }

        if (type->is_void()) { error("variable cannot be void"); break; }

        Variable* var = symbols_.add_global(name, type);
        if (!var) { error("duplicate global variable or too many globals"); break; }

        Expr* init = nullptr;
        if (accept("=")) init = parse_expression();
        expect(";");
        if (init) add_global_init(var, init);
    }
}

void Parser::parse_struct() {
    advance();

    char name[16];
    if (!accept_id(name, sizeof name)) { error("expected struct name"); return; }

    if (types_.find_struct(name)) { error("duplicate struct"); return; }

    StructType* type = types_.add_struct(name);
    if (!type) { error("too many structs"); return; }

    expect("{");
    while (!op("}") && tok_.kind != Tok::Eof && !diag_.failed()) {
        Type* field_type = parse_declarator(parse_type());
        if (!field_type) break;
        if (field_type->is_void()) { error("field cannot be void"); break; }

        char field_name[16];
        if (!accept_id(field_name, sizeof field_name)) { error("expected field name"); break; }

        if (!type->add_field(field_name, field_type)) error("duplicate or too many fields");
        expect(";");
    }
    expect("}");
    accept(";");

    type->finish();
}

void Parser::parse_params(Function* fn) {
    expect("(");

    if (op(")")) { advance(); return; }

    for (;;) {
        Type* type = parse_declarator(parse_type());
        if (!type) break;

        if (type->is_void()) {
            if (fn->param_count == 0 && op(")")) { advance(); return; }
            error("void parameter must be the only parameter");
            break;
        }
        if (type->is_struct()) { error("struct parameters are not supported"); break; }

        char name[16];
        if (!accept_id(name, sizeof name)) { error("expected parameter name"); break; }
        if (fn->param_count >= 8) { error("too many parameters"); break; }

        Variable* var = make<Variable>();
        copy_name(var->name, sizeof var->name, name);
        var->type = type;
        var->storage = Storage::Param;
        var->offset = fn->param_count;

        fn->params[fn->param_count++] = var;
        if (!scopes_[depth_ - 1].bind(var)) error("duplicate parameter");

        if (accept(",")) continue;
        break;
    }

    expect(")");
}

void Parser::parse_function(Type* ret, const char* name) {
    if (ret->is_struct()) { error("struct return types are not supported"); return; }

    Function* fn = symbols_.add_function(name, ret);
    if (!fn) { error("duplicate function or too many functions"); return; }

    function_ = fn;
    frame_ = 0;
    push_scope();

    parse_params(fn);
    if (same(fn->name, "main") && fn->param_count != 0) error("main() cannot take parameters");

    if (!op("{")) {
        error("expected function body");
        pop_scope();
        function_ = nullptr;
        return;
    }

    fn->body = parse_block();
    fn->frame_size = align_up(frame_, 4);

    pop_scope();
    function_ = nullptr;
}

void Parser::add_global_init(Variable* var, Expr* expr) {
    if (!init_function_) {
        init_function_ = symbols_.add_function("__cc_globals", types_.int_type());
        if (!init_function_) { error("cannot create global initializer"); return; }

        init_body_ = make<BlockStmt>();
        init_function_->body = init_body_;
    }

    AssignStmt* stmt = make<AssignStmt>(make<VarExpr>(var->type, var), expr);
    if (init_body_->count < 64) init_body_->items[init_body_->count++] = stmt;
}

}
