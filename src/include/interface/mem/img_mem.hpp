#pragma once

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
    void *data;
    LocalMemSpace *local_;
    MemSpace(void *data_): data{data_}, local_{nullptr} {}
    MemSpace(void *data_, LocalMemSpace *local_):
        data{data_}, local_{local_} {}
    friend class ::ImageMemoryManager;
public:
    MemSpace(): data{nullptr}, local_{nullptr} {}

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