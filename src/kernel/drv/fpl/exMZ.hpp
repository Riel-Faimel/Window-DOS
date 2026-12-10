#ifndef __kernel_drv_fpl_exMZ_hpp
#define __kernel_drv_fpl_exMZ_hpp

#include <global/type.hpp>
#include <interface/exe_resolv.hpp>

/**
 * 32-bit exMZ executable header, 64 bytes.
 *
 * The layout follows MZ in spirit (header + load image + entry + optional
 * relocation table), but all sizes and addresses are 32-bit and there are
 * no segment/page/CS:IP/SS:SP fields.
 */
#pragma pack(push, 1)
struct exMZ_Header {
    u8 magic[4];                 // "EXMZ"
    u32 header_size;             // bytes, currently 0x40
    u32 file_size;               // whole file length
    u32 image_size;              // bytes copied from the file
    u32 memory_size;             // image_size + bss, >= image_size
    u32 image_base;              // preferred load virtual address
    u32 entry;                   // RVA from image_base
    u32 stack_size;              // user stack bytes, required (> 0)
    u32 relocation_count;        // number of u32 RVA relocation entries
    u32 relocation_table_offset; // file offset of the relocation table
    u32 flags;                   // reserved, 0
    u32 checksum;                // reserved, 0
    u32 reserved[4];
};
#pragma pack(pop)

static_assert(sizeof(exMZ_Header) == 64);
static_assert(__builtin_offsetof(exMZ_Header, image_base) == 0x14);
static_assert(__builtin_offsetof(exMZ_Header, entry) == 0x18);

// Thrown as integers from exMZ::load(); TaskManager catches them. Values are
// offset from MZ's 1..4 so the FPL log code identifies the format.
#define EXMZ_ERR_HEADER 11 // loader state/header is inconsistent
#define EXMZ_ERR_RANGE  12 // base, memory size or entry is out of range
#define EXMZ_ERR_READ   13 // file ended before a required read completed
#define EXMZ_ERR_RELOC  14 // a relocation target falls outside the image

class exMZ : public FormParserLoader {
    CDMHandle *win = nullptr;
    exMZ_Header header{};
    void *entry = nullptr;

public:
    exMZ() = default;
    bool parseloadable(CDMHandle *) override;

    void load() override;

    void *get_entry_point() const override { return entry; }
    ~exMZ() override = default;
};


#endif
