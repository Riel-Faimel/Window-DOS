#pragma once

#include <global/type.hpp>
#include <HL/utility>
#include "cache.hpp"
#include "fat_geometry.hpp"

namespace {

template<typename Table>
class FATTableBase : public SectorView<Table> {
protected:
    using SectorView<Table>::init;
    using SectorView<Table>::get;
    using SectorView<Table>::set;

    u32 fat_sectors = 0;
    unsigned fat_copies = 0;
    unsigned bps = 0;
    u16 read_copy = 0;
    u16 max_cluster = 0;

    FATTableBase() = default;

    void init(size_t start, u32 fat_sectors_, unsigned fat_copies_, u16 max_cluster_,
              unsigned bps_, u16 read_copy_, size_t max_cache) {
        fat_sectors = fat_sectors_;
        fat_copies = fat_copies_;
        bps = bps_;
        read_copy = read_copy_;
        max_cluster = max_cluster_;
        SectorView<Table>::init(start, static_cast<size_t>(fat_sectors_) * fat_copies_,
                                bps_, max_cache);
    }

public:
    u16 cluster_limit() const { return max_cluster; }

    rtl::pair<u16, bool> get_fat(u16 cluster) {
        if (cluster < 2 || cluster > max_cluster) return {0, true};
        return static_cast<Table *>(this)->read_entry(read_copy, cluster);
    }

    bool set_fat(u16 cluster, u16 value) {
        if (cluster < 2 || cluster > max_cluster) return false;
        for (unsigned copy = 0; copy < fat_copies; ++copy)
            if (!static_cast<Table *>(this)->write_entry(static_cast<u16>(copy), cluster, value))
                return false;
        return true;
    }

    rtl::pair<u16, bool> alloc_cluster() {
        for (u32 cluster = 2; cluster <= max_cluster; ++cluster) {
            auto [value, err] = get_fat(static_cast<u16>(cluster));
            if (err) return {0, true};
            if (!value) {
                const u16 c = static_cast<u16>(cluster);
                if (!set_fat(c, Table::EOC)) return {0, true};
                return {c, false};
            }
        }
        return {0, true};
    }

    bool free_chain(u16 cluster) {
        u32 hops = 0;
        while (cluster >= 2 && cluster <= max_cluster) {
            auto [next, err] = get_fat(cluster);
            if (err) return false;
            if (!set_fat(cluster, 0)) return false;
            if (next >= Table::EOC) return true;
            if (next < 2 || next > max_cluster || next >= Table::RESERVED) return false;
            cluster = next;
            if (++hops > max_cluster) return false;
        }
        return cluster == 0 || cluster == 1;
    }

    bool grow(u16 &head, unsigned need) {
        u16 last = 0;
        u32 have = 0;
        const u16 original_head = head;

        if (head >= 2) {
            if (head > max_cluster) return false;
            last = head;
            have = 1;
            u32 hops = 0;

            while (true) {
                auto [next, err] = get_fat(last);
                if (err) return false;
                if (next >= Table::EOC) break;
                if (next < 2 || next > max_cluster || next >= Table::RESERVED) return false;
                last = next;
                ++have;
                if (++hops > max_cluster) return false;
            }
        }

        const u16 original_last = last;
        u16 first_new = 0;
        u16 tail = last;

        auto rollback = [&]() {
            if (tail != original_last) set_fat(original_last, Table::EOC);
            if (first_new) free_chain(first_new);
            head = original_head;
        };

        while (have < need) {
            auto [cluster, err] = alloc_cluster();
            if (err) {
                rollback();
                return false;
            }
            if (!first_new) first_new = cluster;

            if (!last) {
                head = cluster;
            } else if (!set_fat(last, cluster)) {
                set_fat(cluster, 0);
                rollback();
                return false;
            }

            last = cluster;
            tail = cluster;
            ++have;
        }

        return true;
    }
};

}
