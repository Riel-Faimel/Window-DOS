#include "MZ.hpp"
//#define LocalDebug
#include <global/macro.hpp>
#include <interface/hardev/drvhead.hpp>
#include <stdio>
#include <mdk/manager>

extern "C" u8 __kernel_end[]; // linker-provided end of the kernel image

namespace {

constexpr u32 mz_top = 0xA0000u; // keep the image below VGA/EBDA
constexpr u32 mz_align = 0x1000u;

u32 align_up(u32 value, u32 align) {
    return (value + align - 1u) & ~(align - 1u);
}

}

InsideModuleRecord FPLMod head { []() -> FormParserLoader * { return new MZ; } };

bool MZ::parseloadable(CDMHandle *win_) {
    win = nullptr;
    header = MZ_Header{};
    image_offset = 0;
    module_size = 0;
    entry_offset = 0;
    entry = nullptr;

    const unsigned got = driverletterspace.read(&header, win_, 0, sizeof(header));
    if (got < 0x1Cu) {
        LocalDebugInfo(kout << "[MZ] <exception> short header: " << got << '\n';)
        return false;
    }

    if (header.magic != 0x5A4Du) { // 'M' 'Z' in little-endian
        LocalDebugInfo(kout << "[MZ] <exception> bad magic: " << header.magic << '\n';)
        return false;
    }
    if (header.header_size < 2u) return false;
    if (header.last_page_bytes > 512u) return false;
    if (header.pages == 0u) return false;

    const u32 last = header.last_page_bytes ? header.last_page_bytes : 512u;
    const u32 image_size =
        (static_cast<u32>(header.pages) - 1u) * 512u + last;
    const u32 header_bytes = static_cast<u32>(header.header_size) * 16u;

    if (header_bytes < 0x1Cu || header_bytes >= image_size) return false;

    const u32 module = image_size - header_bytes;
    const u32 entry_off =
        static_cast<u32>(header.init_cs) * 16u + header.init_ip;

    if (entry_off >= module) {
        LocalDebugInfo(kout << "[MZ] <exception> entry outside module: "
                            << entry_off << " >= " << module << '\n';)
        return false;
    }

    const u32 reloc_off = header.relocation_table_offset;
    if (header.relocation_count != 0u) {
        if (reloc_off < 0x1Cu) return false;
        const u32 reloc_end =
            reloc_off + static_cast<u32>(header.relocation_count) * 4u;
        if (reloc_end > image_size) return false;
    }

    win = win_;
    image_offset = header_bytes;
    module_size = module;
    entry_offset = entry_off;

    LocalDebugInfo(
        kout << "[MZ] header pages=" << header.pages
             << " image=" << image_size
             << " module=" << module
             << " entry_off=" << entry_off
             << " relocs=" << header.relocation_count
        << '\n';
    )
    return true;
}

void MZ::load() {
    entry = nullptr;

    if (!win || module_size == 0u) throw MZ_ERR_HEADER;

    const u32 base =
        align_up(reinterpret_cast<u32>(__kernel_end), mz_align);
    const u32 extra = static_cast<u32>(header.min_alloc) * 16u;
    const u32 total = module_size + extra;

    if (total < module_size) throw MZ_ERR_RANGE;
    const u32 mapped = align_up(total, mz_align);
    if (base + mapped < base || base + mapped > mz_top) {
        throw MZ_ERR_RANGE;
    }

    void *const image = memorymanager.alloc(
        mem::MemSpace::current(), mapped,
        {.want = base, .ring = 3, .write = 1}
    );
    if (!image) throw MZ_ERR_HEADER;
    if (reinterpret_cast<u32>(image) != base) {
        memorymanager.dlloc(mem::MemSpace::current(), image, mapped);
        throw MZ_ERR_RANGE;
    }

    try {
        const unsigned got = driverletterspace.read(
            image, win, image_offset, module_size
        );
        if (got != module_size) throw MZ_ERR_READ;

        if (extra != 0u) {
            __builtin_memset(
                static_cast<u8 *>(image) + module_size, 0, extra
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
            if (rgot != bytes) throw MZ_ERR_READ;

            for (u32 i = 0; i < count; ++i) {
                const u32 p = i * 4u;
                const u16 offset = static_cast<u16>(
                    table[p] | (table[p + 1u] << 8)
                );
                const u16 segment = static_cast<u16>(
                    table[p + 2u] | (table[p + 3u] << 8)
                );
                const u32 target =
                    static_cast<u32>(offset) +
                    static_cast<u32>(segment) * 16u;

                if (target + 2u > module_size) throw MZ_ERR_RELOC;

                u16 value = 0;
                __builtin_memcpy(
                    &value, static_cast<u8 *>(image) + target, sizeof(value)
                );
                value = static_cast<u16>(
                    value + static_cast<u16>(base >> 4)
                );
                __builtin_memcpy(
                    static_cast<u8 *>(image) + target, &value, sizeof(value)
                );
            }

            done += count;
        }

        entry = reinterpret_cast<void *>(base + entry_offset);

        LocalDebugInfo(
            kout << "[MZ] load base=" << base
                 << " module=" << module_size
                 << " extra=" << extra
                 << " entry=" << reinterpret_cast<u32>(entry)
            << '\n';
        )
    } catch (int code) {
        memorymanager.dlloc(mem::MemSpace::current(), image, mapped);
        throw code;
    }
}
