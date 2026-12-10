#include "exMZ.hpp"
//#define LocalDebug
#include <global/macro.hpp>
#include <interface/hardev/drvhead.hpp>
#include <SrvDevMgr/DLS.hpp>
#include <mm/mm.hpp>
#include <stdio>
#include <mdk/manager>

namespace {

constexpr u32 exmz_page_align = 0x1000u;
constexpr u32 exmz_max_memory = 64u * 1024u * 1024u;

}

InsideModuleRecord FPLMod head {
    []() -> FormParserLoader * { return new exMZ; }
};

bool exMZ::parseloadable(CDMHandle *win_) {
    win = nullptr;
    header = exMZ_Header{};
    entry = nullptr;

    const unsigned got = driverletterspace.read(
        &header, win_, 0, sizeof(header)
    );
    if (got != sizeof(header)) {
        LocalDebugInfo(kout << "[exMZ] <exception> short header: "
                            << got << '\n';)
        return false;
    }

    if (header.magic[0] != 'E' || header.magic[1] != 'X' ||
        header.magic[2] != 'M' || header.magic[3] != 'Z') {
        return false;
    }
    if (header.header_size < sizeof(exMZ_Header)) return false;
    if (header.image_size == 0u) return false;
    if (header.memory_size < header.image_size) return false;
    if (header.memory_size > exmz_max_memory) return false;
    if (header.image_base == 0u) return false;
    if ((header.image_base & (exmz_page_align - 1u)) != 0u) return false;
    if (header.image_base + header.memory_size < header.image_base) {
        return false;
    }
    if (header.entry >= header.image_size) return false;
    if (header.file_size < header.header_size) return false;
    if (header.image_size > header.file_size - header.header_size) {
        return false;
    }

    if (header.relocation_count != 0u) {
        const u32 image_end = header.header_size + header.image_size;
        const u32 table_offset = header.relocation_table_offset;

        if (table_offset < image_end) return false;
        if (header.relocation_count >
            (0xFFFFFFFFu - table_offset) / 4u) {
            return false;
        }
        const u32 table_end =
            table_offset + header.relocation_count * 4u;
        if (table_end > header.file_size) return false;
    }

    win = win_;

    LocalDebugInfo(
        kout << "[exMZ] header image=" << header.image_size
             << " memory=" << header.memory_size
             << " base=" << header.image_base
             << " entry=" << header.entry
             << " relocs=" << header.relocation_count
        << '\n';
    )
    return true;
}

void exMZ::load() {
    entry = nullptr;

    if (!win || header.image_size == 0u ||
        header.memory_size < header.image_size) {
        throw EXMZ_ERR_HEADER;
    }

    void *const image = memorymanager.alloc(
        mem::MemSpace::current(), header.memory_size,
        {.want = header.image_base, .ring = 3, .write = 1}
    );
    if (!image) throw EXMZ_ERR_HEADER;

    const u32 actual_base = reinterpret_cast<u32>(image);
    if (actual_base != header.image_base) {
        memorymanager.dlloc(
            mem::MemSpace::current(), image, header.memory_size
        );
        throw EXMZ_ERR_RANGE;
    }

    try {
        const unsigned got = driverletterspace.read(
            image, win, header.header_size, header.image_size
        );
        if (got != header.image_size) throw EXMZ_ERR_READ;

        const u32 bss_size = header.memory_size - header.image_size;
        if (bss_size != 0u) {
            __builtin_memset(
                static_cast<u8 *>(image) + header.image_size,
                0, bss_size
            );
        }

        constexpr u32 batch = 32u;
        u8 table[batch * 4u];
        u32 done = 0;
        while (done < header.relocation_count) {
            u32 count = header.relocation_count - done;
            if (count > batch) count = batch;
            const u32 bytes = count * 4u;

            const unsigned rgot = driverletterspace.read(
                table, win,
                header.relocation_table_offset + done * 4u,
                bytes
            );
            if (rgot != bytes) throw EXMZ_ERR_READ;

            for (u32 i = 0; i < count; ++i) {
                const u32 p = i * 4u;
                const u32 rva =
                    static_cast<u32>(table[p]) |
                    (static_cast<u32>(table[p + 1u]) << 8) |
                    (static_cast<u32>(table[p + 2u]) << 16) |
                    (static_cast<u32>(table[p + 3u]) << 24);

                if (header.image_size < 4u ||
                    rva > header.image_size - 4u) {
                    throw EXMZ_ERR_RELOC;
                }

                u32 value = 0;
                __builtin_memcpy(
                    &value, static_cast<u8 *>(image) + rva,
                    sizeof(value)
                );
                value += actual_base - header.image_base;
                __builtin_memcpy(
                    static_cast<u8 *>(image) + rva,
                    &value, sizeof(value)
                );
            }

            done += count;
        }

        entry = reinterpret_cast<void *>(
            header.image_base + header.entry
        );

        LocalDebugInfo(
            kout << "[exMZ] load base=" << header.image_base
                 << " image=" << header.image_size
                 << " memory=" << header.memory_size
                 << " entry=" << reinterpret_cast<u32>(entry)
            << '\n';
        )
    } catch (int code) {
        memorymanager.dlloc(
            mem::MemSpace::current(), image, header.memory_size
        );
        throw code;
    }
}
