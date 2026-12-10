#include "symbol.hpp"
#include "arena.hpp"

namespace cc {

void Scope::reset() {
    count_ = 0;
}

bool Scope::bind(Variable* var) {
    if (!var || count_ >= 64) return false;
    if (lookup(var->name)) return false;

    copy_name(items_[count_].name, sizeof items_[0].name, var->name);
    items_[count_].var = var;
    ++count_;
    return true;
}

Variable* Scope::lookup(const char* name) const {
    for (unsigned i = count_; i > 0; --i)
        if (same(items_[i - 1].name, name)) return items_[i - 1].var;
    return nullptr;
}

Symbols::Symbols(Arena& arena): arena_(arena) {}

Variable* Symbols::add_global(const char* name, Type* type) {
    if (!type || global_count_ >= 128) return nullptr;
    if (find_global(name)) return nullptr;

    Variable* var = arena_.make<Variable>();
    if (!var) return nullptr;

    copy_name(var->name, sizeof var->name, name);
    var->type = type;
    var->storage = Storage::Global;
    var->offset = align_up(global_used_, type->align() > 4 ? 4 : type->align());
    global_used_ = var->offset + type->size();
    globals_[global_count_++] = var;
    return var;
}

Variable* Symbols::find_global(const char* name) const {
    for (unsigned i = 0; i < global_count_; ++i)
        if (same(globals_[i]->name, name)) return globals_[i];
    return nullptr;
}

Function* Symbols::add_function(const char* name, Type* ret) {
    if (!ret || function_count_ >= 64) return nullptr;
    if (find_function(name)) return nullptr;

    Function* fn = &functions_[function_count_];
    copy_name(fn->name, sizeof fn->name, name);
    fn->ret = ret;
    fn->index = function_count_;
    ++function_count_;
    return fn;
}

Function* Symbols::find_function(const char* name) const {
    for (unsigned i = 0; i < function_count_; ++i)
        if (same(functions_[i].name, name)) return const_cast<Function*>(&functions_[i]);
    return nullptr;
}

}
