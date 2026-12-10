#include "types.hpp"
#include "util.hpp"

namespace cc {

void StructType::set_name(const char* name) {
    copy_name(name_, sizeof name_, name);
}

bool StructType::add_field(const char* name, Type* type) {
    if (count_ >= 16 || !type) return false;
    if (find(name)) return false;

    copy_name(fields_[count_].name, sizeof fields_[0].name, name);
    fields_[count_].type = type;
    fields_[count_].offset = 0;
    ++count_;
    return true;
}

StructType::Field* StructType::find(const char* name) {
    for (unsigned i = 0; i < count_; ++i)
        if (same(fields_[i].name, name)) return &fields_[i];
    return nullptr;
}

void StructType::finish() {
    unsigned offset = 0;
    unsigned align = 1;

    for (unsigned i = 0; i < count_; ++i) {
        Type* type = fields_[i].type;
        if (type->align() > align) align = type->align();
        offset = align_up(offset, type->align());
        fields_[i].offset = offset;
        offset += type->size();
    }

    set_layout(align_up(offset, align), align);
}

PointerType* TypeSystem::pointer_to(Type* base) {
    for (unsigned i = 0; i < pointer_count_; ++i)
        if (pointers_[i].base() == base) return &pointers_[i];

    if (pointer_count_ >= 64) return &pointers_[0];
    pointers_[pointer_count_].set_base(base);
    return &pointers_[pointer_count_++];
}

StructType* TypeSystem::find_struct(const char* name) {
    for (unsigned i = 0; i < struct_count_; ++i)
        if (same(structs_[i].name(), name)) return &structs_[i];
    return nullptr;
}

StructType* TypeSystem::add_struct(const char* name) {
    if (struct_count_ >= 16) return nullptr;

    StructType* type = &structs_[struct_count_++];
    type->set_name(name);
    return type;
}

}
