#ifndef __kernel_TM_exec_form_MZ_hpp
#define __kernel_TM_exec_form_MZ_hpp

#include <global/type.hpp>
#include <interface/exe_resolv.hpp>

/**
 * Standard DOS MZ (EXE) header, 64 bytes including the DOS 4.x extension.
 * Fields are little-endian on disk; this is only used on x86.
 */
#pragma pack(push, 1)
struct MZ_Header {
    u16 magic;
    u16 last_page_bytes;
    u16 pages;
    u16 relocation_count;
    u16 header_size;
    u16 min_alloc;
    u16 max_alloc;
    u16 init_ss;
    u16 init_sp;
    u16 checksum;
    u16 init_ip;
    u16 init_cs;
    u16 relocation_table_offset;
    u16 overlay_number;
    u16 reserved[4];
    u16 oem_id;
    u16 oem_info;
    u16 reserved2[10];
    u32 new_header_offset; // e_lfanew, unused here (PE is not handled)
};
#pragma pack(pop)

static_assert(sizeof(MZ_Header) == 64);
static_assert(__builtin_offsetof(MZ_Header, relocation_table_offset) == 0x18);
static_assert(__builtin_offsetof(MZ_Header, new_header_offset) == 0x3C);

// Thrown as integers from MZ::load(); TaskManager catches them and reports
// UnknowFormat. Keep the values stable so the log code stays meaningful.
#define MZ_ERR_HEADER 1 // loader state/header is inconsistent
#define MZ_ERR_RANGE  2 // base, allocation size or entry is out of range
#define MZ_ERR_READ   3 // file ended before a required read completed
#define MZ_ERR_RELOC  4 // a relocation target falls outside the module

class MZ : public FormParserLoader {
    CDMHandle *win = nullptr;
    MZ_Header header{};
    u32 image_offset = 0; // header_size * 16
    u32 module_size = 0;  // image_size - header_size
    u32 entry_offset = 0; // init_cs * 16 + init_ip
    void *entry = nullptr;

public:
    MZ() = default;
    bool parseloadable(CDMHandle *) override;

    void load() override;

    void *get_entry_point() const override { return entry; }
    ~MZ() override = default;
};


#endif
