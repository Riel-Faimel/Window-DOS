#pragma once

#include <interface/mem/allocable.hpp>

struct nopage : public mem::ImageMemoryManager {
    nopage();

    void *alloc() override;
    void dlloc(void *) override;

    void *alloc(void *, size_t, MemAttr) override;
    void dlloc(void *, void *, size_t) override;

    void *operator new(size_t);
    void operator delete(void *);
};