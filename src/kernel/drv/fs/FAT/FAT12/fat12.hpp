#pragma once

#include "../fat_volume.hpp"

namespace {

template<typename T>
class FAT12Table : public FATTableBase<FAT12Table<T>> {
public:
    static constexpr u16 EOC = 0xFF8;
    static constexpr u16 BAD = 0xFF7;
    static constexpr u16 RESERVED = 0xFF0;
    static constexpr u16 CLEAN = 0x0800;

    FAT12Table(LogicalDisk *, const FatGeometry &geo) {
        this->init(geo.reserved, geo.fat_sectors, geo.fat_copies,
                   geo.max_cluster, geo.bps, geo.read_copy, 8);
    }

    rtl::pair<u16, FatStatus> read_entry(u16 copy, u16 cluster) {
        const size_t off = static_cast<size_t>(copy) * this->fat_sectors * this->bps +
                           static_cast<size_t>(cluster) + cluster / 2;
        auto [lo, el] = this->get(off);
        auto [hi, eh] = this->get(off + 1);
        if (el != FatStatus::Ok) return {0, el};
        if (eh != FatStatus::Ok) return {0, eh};

        const u16 word = static_cast<u16>(lo | (hi << 8));
        return {(cluster & 1) ? static_cast<u16>((word >> 4) & 0x0FFF)
                              : static_cast<u16>(word & 0x0FFF), FatStatus::Ok};
    }

    FatStatus write_entry(u16 copy, u16 cluster, u16 value) {
        const size_t off = static_cast<size_t>(copy) * this->fat_sectors * this->bps +
                           static_cast<size_t>(cluster) + cluster / 2;
        auto [lo, el] = this->get(off);
        auto [hi, eh] = this->get(off + 1);
        if (el != FatStatus::Ok) return el;
        if (eh != FatStatus::Ok) return eh;

        u16 word = static_cast<u16>(lo | (hi << 8));
        if (cluster & 1)
            word = static_cast<u16>((word & 0x000F) | ((value & 0x0FFF) << 4));
        else
            word = static_cast<u16>((word & 0xF000) | (value & 0x0FFF));

        FatStatus err = this->set(off, static_cast<u8>(word & 0xFF));
        if (err != FatStatus::Ok) return err;
        return this->set(off + 1, static_cast<u8>((word >> 8) & 0xFF));
    }

    unsigned disk_read(void *b, u32 s, u32 c) {
        return static_cast<T *>(this)->disk_read(b, s, c);
    }
    unsigned disk_write(void *b, u32 s, u32 c) {
        return static_cast<T *>(this)->disk_write(b, s, c);
    }
};

class FAT12 final : public FATVolume<FAT12, FAT12Table> {
public:
    using FATVolume::FATVolume;
};

}
