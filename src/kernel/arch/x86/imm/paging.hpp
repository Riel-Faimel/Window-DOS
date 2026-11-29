#pragma once

#include <global/type.hpp>
#include <global/memory.hpp>
#include <interface/mem/allocable.hpp>

namespace arch {

using namespace mem;

// 32-bit x86 page-directory entry.  All fields are named; callers must not
// use raw shifts/masks on the directory.
struct PageDirectoryEntry {
    u32 present  : 1;
    u32 rw       : 1;
    u32 user     : 1;
    u32 pwt      : 1;
    u32 pcd      : 1;
    u32 accessed : 1;
    u32 dirty    : 1; // PAT for a 4MB PDE
    u32 ps       : 1; // 1 = 4MB page
    u32 global   : 1;
    u32 avail    : 3;
    u32 address  : 20;

    u32 frame() const { return address << 12; }
    void set_frame(u32 base) { address = (base >> 12) & 0xFFFFFu; }
};

// 32-bit x86 page-table entry.
struct PageTableEntry {
    u32 present  : 1;
    u32 rw       : 1;
    u32 user     : 1;
    u32 pwt      : 1;
    u32 pcd      : 1;
    u32 accessed : 1;
    u32 dirty    : 1;
    u32 pat      : 1;
    u32 global   : 1;
    u32 avail    : 3;
    u32 address  : 20;

    u32 frame() const { return address << 12; }
    void set_frame(u32 base) { address = (base >> 12) & 0xFFFFFu; }
};

static_assert(sizeof(PageDirectoryEntry) == 4u);
static_assert(sizeof(PageTableEntry) == 4u);

class paging : public ImageMemoryUnit {
    PageDirectoryEntry *kernel_pd = nullptr;
    void enable_paging(ImageMemoryUnit *prev);
public:
    class Local : public LocalImageMemoryMap, public LocalMemSpace {
        PageDirectoryEntry *pd_;
    public:
        explicit Local(PageDirectoryEntry *pd): pd_{pd} {}
        PageDirectoryEntry *pd() const { return pd_; }
    };

    paging();
    ~paging() override;

    void onmod(ImageMemoryUnit *prev) override;
    void offmod() override;

    mem::LocalImageMemoryMap *alloc() override;
    void dlloc(mem::LocalImageMemoryMap *) override;

    bool map(mem::LocalImageMemoryMap *, mem::ImageMemoryMap, MemAttr) override;
    void unmap(mem::LocalImageMemoryMap *, mem::ImageMemoryMap) override;

    mem::LocalMemSpace *resolve(mem::MemSpace) override;
};

} // namespace arch
