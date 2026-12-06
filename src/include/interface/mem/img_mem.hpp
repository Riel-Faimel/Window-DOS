#pragma once

#include <global/type.hpp>

namespace mem {

class LocalMemSpace {
public:
    virtual ~LocalMemSpace() = default;
};
    
class LocalImageMemoryMap {
public:
    virtual ~LocalImageMemoryMap() = default;
};

class MemSpace {
    inline static char current_mark = 0;

    void *data;
    LocalMemSpace *local_;
    MemSpace(void *data_): data{data_}, local_{nullptr} {}
    MemSpace(void *data_, LocalMemSpace *local_):
        data{data_}, local_{local_} {}
    friend class ::ImageMemoryManager;
public:
    MemSpace(): data{nullptr}, local_{nullptr} {}

    static MemSpace root() { return MemSpace{}; }

    static MemSpace current() {
        MemSpace ms{};
        ms.data = &current_mark;
        return ms;
    }

    bool is_current() const { return data == &current_mark; }

    LocalMemSpace *local() const { return local_; }
};
    
struct ImageMemoryMap {
    Address preimage;
    void *image;
    ByteNum len;

    bool operator== (const ImageMemoryMap &oth) const {
        return image == oth.image && preimage == oth.preimage && len == oth.len;
    }
};


} // namespace mem 