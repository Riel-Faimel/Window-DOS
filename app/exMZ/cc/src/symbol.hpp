#ifndef __cc_symbol_hpp
#define __cc_symbol_hpp

#include "types.hpp"
#include "util.hpp"

namespace cc {

class Arena;
struct Stmt;

enum class Storage : unsigned { Global, Local, Param };

struct Variable {
    char name[16] = {};
    Type* type = nullptr;
    Storage storage = Storage::Global;
    unsigned offset = 0;
};

struct Function {
    char name[16] = {};
    Type* ret = nullptr;
    Variable* params[8] = {};
    unsigned param_count = 0;
    Stmt* body = nullptr;
    unsigned frame_size = 0;
    unsigned index = 0;
};

class Scope {
public:
    void reset();
    bool bind(Variable* var);
    Variable* lookup(const char* name) const;
    unsigned count() const { return count_; }

private:
    struct Binding {
        char name[16] = {};
        Variable* var = nullptr;
    };

    Binding items_[64] = {};
    unsigned count_ = 0;
};

class Symbols {
public:
    explicit Symbols(Arena& arena);

    Variable* add_global(const char* name, Type* type);
    Variable* find_global(const char* name) const;
    unsigned global_size() const { return global_used_; }

    Function* add_function(const char* name, Type* ret);
    Function* find_function(const char* name) const;
    unsigned function_count() const { return function_count_; }
    Function* function(unsigned index) { return &functions_[index]; }

private:
    Arena& arena_;
    Variable* globals_[128] = {};
    unsigned global_count_ = 0;
    unsigned global_used_ = 0;
    Function functions_[64] = {};
    unsigned function_count_ = 0;
};

}

#endif
