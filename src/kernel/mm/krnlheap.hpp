#ifndef __kernel_mm_kernelheap_hpp
#define __kernel_mm_kernelheap_hpp

#include <global/type.hpp>
#include <global/memory.hpp>

namespace mem {

constexpr size_t SizeClassCount = 17;
    
class KernelHeapFormat {
protected:
#pragma pack(push, 1)
    struct ObjHeader {
        union {
            Pointer<ObjHeader> next; // in list
            BoxLevel level; // box allocated
            SegmentSize pages; // signal allocated
        };
        u16 head_guard;
        // Keep sizeof(ObjHeader) == 8 so the payload after the header is
        // naturally aligned and every size-class slot can stay 8-aligned.
        u16 _pad = 0;
    };
    /**
     * with u16 tail_guard behand object
     */

    struct SubZone {
        void *end = nullptr;
        u16 objsize = 0;
        enum class Type : u16 {
            nul,
            end,
            inl,
        } type = Type::end;

        bool is_end_dc();
        bool is_free_dc();
    };

    struct ObjZone {
        ObjHeader *obj_start = nullptr;
        BoxNum obj_count = 0;
        BoxNum free_count = 0;
        u32 level = 0;
    };

    struct PageHead {
        u32 magic;
        PageHead* prev = nullptr;
        PageHead* next = nullptr;
        void *page_end = 0;

        PageHead(void *endaddr);
        PageHead *next_node() { return next; }
        u32 get_free_size();

        struct tran {
            SubZone *base;
            tran(PageHead *p): base{(SubZone *)(p+1)}{}
            tran(SubZone *sz): base{sz}{}

            struct iterator {
                SubZone *ptr;

                iterator(SubZone *p): ptr{p}{}
                SubZone &operator*() { return *ptr; }
                bool operator!= (const iterator &oth) {
                    return ptr != oth.ptr;
                }
                iterator &operator++();
            };
            iterator begin() { return {base}; }
            iterator end() { return {nullptr}; }
        };
        tran subzone_tranveser() { return {this}; }
        tran subzone_tranveser(SubZone *ptr) { return {ptr}; }

        bool create_subzone(SubZone *free_sz, size_t size);
    };

    struct SuperBlock {
        u32 magic;
        PageHead* page_head = nullptr;
        ObjZone free_zones[SizeClassCount] = {};
        PageNum total_pages = PageNum{0u};
    };
#pragma pack(pop)

    SuperBlock* sb = nullptr;

    /**
     * format: input one L_Page, format as 
     * -------------------------->
     * |super block|page head|free
     * 
     * include: input one L_Page, format and
     * regist into super block(need formated)
     */
    void format(void *);
    PageHead *include(PagePackage);

    SubZone* createzone(u32 level);
    void deletezone(SubZone* zone);
    void format_subzone(SubZone *, u32);

    // Object box manage
    void deleteobj(ObjHeader *);

    // search
    PageHead *search_page(void *);
    SubZone *search_zone(void *, PageHead *);

    // zip helpers
    bool page_is_empty(PageHead *);
    void unlink_page_free_objects(PageHead *);

    KernelHeapFormat();
    

    constexpr static size_t HeapAlign = 8;
    constexpr static u16 size_classes[SizeClassCount] = {
        16, 24, 32, 48, 64, 96, 128, 192, 256,
        384, 512, 768, 1024, 1536, 2048, 3072, 4096
    };
    constexpr static size_t slot_size(u32 level) {
        const size_t raw = sizeof(KernelHeapFormat::ObjHeader) + size_classes[level] + sizeof(u16);
        return (raw + HeapAlign - 1) & ~(HeapAlign - 1);
    }
    constexpr static int size_to_level(u32 size) {
        u32 label = 0;
        for (auto l : size_classes) {
            if (l >= size) return label;
            label++;
        }
        return -1;
    }
};

} // namespace mem 

struct KernelHeap : public mem::KernelHeapFormat {
    mem::MemStatus heap_status();
    KernelHeap();
    void *alloc(size_t);
    void dlloc(void *, size_t = -1);
    void zip();
};

extern KernelHeap heap;

#endif