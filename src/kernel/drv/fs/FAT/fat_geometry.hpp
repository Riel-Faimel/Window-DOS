#pragma once

#include <global/type.hpp>
#include <HL/utility>
#include <interface/knlobj/knlobj.hpp>
#include <interface/knlobj/converter.hpp>
#include "fat_struc.hpp"

namespace {

enum class FatKind : u8 {
    Invalid,
    FAT12,
    FAT16,
    FAT32,
};

struct FatGeometry {
    using MatchDegree = Converter::MatchDegree;

    FatKind kind = FatKind::Invalid;
    unsigned bps = 0;
    unsigned spc = 0;
    unsigned reserved = 0;
    unsigned fat_sectors = 0;
    unsigned fat_copies = 0;
    unsigned root_entries = 0;
    u32 root_start = 0;
    u32 root_sectors = 0;
    u32 first_data = 0;
    u32 total_sectors = 0;
    u32 cluster_count = 0;
    u16 max_cluster = 0;
    u16 read_copy = 0;

    static rtl::pair<FatGeometry, MatchDegree> read(LogicalDisk *part) {
        FatGeometry geo;
        if (!part) return {geo, MatchDegree::Unknow};

        BPB bpb{};
        if (part->read(bpb.buf, 0, 0, 1) != 512) return {geo, MatchDegree::Unknow};

        if (bpb.boot_sector_sign != 0xAA55) return {geo, MatchDegree::Unknow};
        if (!((bpb.jmp[0] == 0xEB && bpb.jmp[2] == 0x90) || bpb.jmp[0] == 0xE9))
            return {geo, MatchDegree::MatchBad};

        DiskInfo *info = part->info();
        if (!info) return {geo, MatchDegree::MatchBad};
        if (info->su_size != 512) return {geo, MatchDegree::MatchBad};

        const unsigned bps = bpb.bytes_per_sector;
        if (bps != 512 && bps != 1024 && bps != 2048 && bps != 4096)
            return {geo, MatchDegree::MatchBad};

        const unsigned spc = bpb.sectors_per_cluster;
        if (!spc || (spc & (spc - 1)) || spc > 128) return {geo, MatchDegree::MatchBad};
        if (static_cast<u32>(bps) * spc > 32768) return {geo, MatchDegree::MatchBad};

        const unsigned reserved = bpb.reserved_sectors;
        const unsigned fat_copies = bpb.fat_table_count;
        const unsigned root_entries = bpb.root_entry_num;
        const unsigned fat_sectors = bpb.sector_per_fat_table;
        const unsigned media = bpb.medis_type_descriptor;

        if (!reserved) return {geo, MatchDegree::MatchBad};
        if (fat_copies < 1 || fat_copies > 4) return {geo, MatchDegree::MatchBad};
        if (!root_entries) return {geo, MatchDegree::MatchBad};
        if (!fat_sectors) return {geo, MatchDegree::MatchBad};
        if (!(media == 0xF0 || (media >= 0xF8 && media <= 0xFF)))
            return {geo, MatchDegree::MatchBad};

        const u32 tot16 = bpb.total_sectors_16;
        const u32 tot32 = bpb.total_sectors_32;
        if (tot16 && tot32) return {geo, MatchDegree::MatchBad};
        const u32 total = tot16 ? tot16 : tot32;
        if (!total) return {geo, MatchDegree::MatchBad};

        const u32 root_sectors = (static_cast<u32>(root_entries) * 32 + bps - 1) / bps;
        const u64 first_data64 =
            static_cast<u64>(reserved) + static_cast<u64>(fat_copies) * fat_sectors + root_sectors;
        if (first_data64.low >= total) return {geo, MatchDegree::MatchBad};
        const u32 first_data = first_data64.low;

        const u32 cluster_count = (total - first_data) / spc;
        if (!cluster_count) return {geo, MatchDegree::MatchBad};

        const u64 volume_bytes = static_cast<u64>(total) * bps;
        const u64 part_bytes = info->su_num * static_cast<u32>(info->su_size);
        if (volume_bytes > part_bytes) return {geo, MatchDegree::MatchBad};

        FatKind kind = FatKind::Invalid;
        u16 max_cluster = 0;
        if (cluster_count < 4085) {
            kind = FatKind::FAT12;
            max_cluster = static_cast<u16>(cluster_count + 1);
            if (max_cluster > 0xFF5) return {geo, MatchDegree::MatchBad};
            if (max_cluster >= 0xFF0) max_cluster = 0xFEF;
            u64 entries = static_cast<u64>(fat_sectors) * bps;
            entries = entries * 2u;
            entries = entries / 3u;
            if (entries < static_cast<u64>(cluster_count) + 2u)
                return {geo, MatchDegree::MatchBad};
        } else if (cluster_count <= 65524) {
            kind = FatKind::FAT16;
            max_cluster = static_cast<u16>(cluster_count + 1);
            if (max_cluster > 0xFFF5) return {geo, MatchDegree::MatchBad};
            if (max_cluster >= 0xFFF0) max_cluster = 0xFFEF;
            const u64 entries = static_cast<u64>(fat_sectors) * bps / 2u;
            if (entries < static_cast<u64>(cluster_count) + 2u)
                return {geo, MatchDegree::MatchBad};
        } else {
            geo.kind = FatKind::FAT32;
            return {geo, MatchDegree::MatchBad};
        }

        const unsigned ratio = bps / 512;
        u16 read_copy = 0;
        bool have_copy = false;

        for (unsigned copy = 0; copy < fat_copies; ++copy) {
            const u32 fat_lba =
                (reserved + copy * fat_sectors) * ratio;
            u8 raw[512];
            if (part->read(raw, fat_lba, 0, 1) != 512) continue;

            u16 e0 = 0;
            u16 e1 = 0;
            if (kind == FatKind::FAT12) {
                const u16 b0 = raw[0], b1 = raw[1], b2 = raw[2];
                e0 = static_cast<u16>(b0 | ((b1 & 0x0F) << 8));
                e1 = static_cast<u16>(((b1 >> 4) | (b2 << 4)) & 0x0FFF);
                if (e0 != (0xF00 | media)) continue;
                // FAT[1] bit 11 is the clean-shutdown flag.  A dirty volume has
                // it clear, so compare with the clean bit forced on.
                if ((e1 | 0x0800) < 0xFF8) continue;
            } else {
                e0 = static_cast<u16>(raw[0] | (raw[1] << 8));
                e1 = static_cast<u16>(raw[2] | (raw[3] << 8));
                if (e0 != (0xFF00 | media)) continue;
                if ((e1 | 0x8000) < 0xFFF8) continue;
            }

            read_copy = static_cast<u16>(copy);
            have_copy = true;
            break;
        }

        if (!have_copy) return {geo, MatchDegree::MatchBad};

        geo.kind = kind;
        geo.bps = bps;
        geo.spc = spc;
        geo.reserved = reserved;
        geo.fat_sectors = fat_sectors;
        geo.fat_copies = fat_copies;
        geo.root_entries = root_entries;
        geo.root_start = reserved + fat_copies * fat_sectors;
        geo.root_sectors = root_sectors;
        geo.first_data = first_data;
        geo.total_sectors = total;
        geo.cluster_count = cluster_count;
        geo.max_cluster = max_cluster;
        geo.read_copy = read_copy;

        return {geo, MatchDegree::Match};
    }
};

}
