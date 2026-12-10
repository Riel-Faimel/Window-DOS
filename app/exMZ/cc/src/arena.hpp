#ifndef __cc_arena_hpp
#define __cc_arena_hpp

#include <stddef.h>

inline void* operator new(size_t, void* p) noexcept { return p; }

namespace cc {

/** Bump allocator: all compiler objects live for the whole compile. */
class Arena {
public:
    Arena(unsigned char* memory, unsigned capacity)
        : memory_(memory), capacity_(capacity), used_(0) {}

    template <class T, class... Args>
    T* make(Args... args) {
        const unsigned need = (sizeof(T) + 3u) & ~3u;
        if (used_ + need > capacity_) return nullptr;
        T* p = new (memory_ + used_) T(args...);
        used_ += need;
        return p;
    }

    unsigned used() const { return used_; }

private:
    unsigned char* memory_;
    unsigned capacity_;
    unsigned used_;
};

}

#endif
