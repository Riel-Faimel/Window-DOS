#ifndef __cc_types_hpp
#define __cc_types_hpp

namespace cc {

class Type {
public:
    enum Kind : unsigned { Int, Char, Void, Struct, Pointer };

    Type(Kind kind, unsigned size, unsigned align)
        : kind_(kind), size_(size), align_(align) {}
    virtual ~Type() = default;

    Kind kind() const { return kind_; }
    unsigned size() const { return size_; }
    unsigned align() const { return align_; }
    bool is_struct() const { return kind_ == Struct; }
    bool is_pointer() const { return kind_ == Pointer; }
    bool is_void() const { return kind_ == Void; }
    bool is_scalar() const {
        return kind_ == Int || kind_ == Char || kind_ == Pointer;
    }
    virtual const char* name() const = 0;

protected:
    void set_layout(unsigned size, unsigned align) {
        size_ = size;
        align_ = align;
    }

private:
    Kind kind_;
    unsigned size_;
    unsigned align_;
};

class IntType : public Type {
public:
    IntType(): Type(Int, 4, 4) {}
    const char* name() const override { return "int"; }
};

class CharType : public Type {
public:
    CharType(): Type(Char, 1, 1) {}
    const char* name() const override { return "char"; }
};

class VoidType : public Type {
public:
    VoidType(): Type(Void, 0, 1) {}
    const char* name() const override { return "void"; }
};

class PointerType : public Type {
public:
    PointerType(): Type(Pointer, 4, 4), base_(nullptr) {}
    explicit PointerType(Type* base): Type(Pointer, 4, 4), base_(base) {}
    const char* name() const override { return "pointer"; }
    Type* base() const { return base_; }
    void set_base(Type* base) { base_ = base; }

private:
    Type* base_;
};

class StructType : public Type {
public:
    struct Field {
        char name[16];
        Type* type;
        unsigned offset;
    };

    StructType(): Type(Struct, 0, 1) {}

    const char* name() const override { return name_; }
    void set_name(const char* name);
    bool add_field(const char* name, Type* type);
    Field* find(const char* name);
    unsigned field_count() const { return count_; }
    Field* field(unsigned index) { return &fields_[index]; }
    void finish();

private:
    char name_[16] = {};
    Field fields_[16] = {};
    unsigned count_ = 0;
};

class TypeSystem {
public:
    TypeSystem() = default;

    IntType* int_type() { return &int_; }
    CharType* char_type() { return &char_; }
    VoidType* void_type() { return &void_; }

    PointerType* pointer_to(Type* base);
    StructType* find_struct(const char* name);
    StructType* add_struct(const char* name);

private:
    IntType int_;
    CharType char_;
    VoidType void_;
    PointerType pointers_[64] = {};
    unsigned pointer_count_ = 0;
    StructType structs_[16];
    unsigned struct_count_ = 0;
};

}

#endif
