#pragma once

#include <global/type.hpp>
#include <HL/utility>
#include <HL/array>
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
    FatStatus flush() { return SectorView<Table>::flush(); }

    rtl::pair<u16, FatStatus> get_reserved(u16 index) {
        if (index > 1)
            throw exception::FAT16{exception::FAT16::Fault::BadIndex};
        return static_cast<Table *>(this)->read_entry(read_copy, index);
    }

    FatStatus set_reserved(u16 index, u16 value) {
        if (index > 1)
            throw exception::FAT16{exception::FAT16::Fault::BadIndex};
        for (unsigned copy = 0; copy < fat_copies; ++copy)
            if (static_cast<Table *>(this)->write_entry(
                    static_cast<u16>(copy), index, value) != FatStatus::Ok)
                return FatStatus::IoError;
        return FatStatus::Ok;
    }

    FatStatus repair_copies() {
        if (fat_copies < 2) return FatStatus::Ok;

        const size_t bytes = static_cast<size_t>(fat_sectors) * bps;
        if (!bytes) throw exception::FAT16{exception::FAT16::Fault::InconsistentState};

        for (size_t i = 0; i < bytes; ++i) {
            auto [src, err] = get(static_cast<size_t>(read_copy) * bytes + i);
            if (err != FatStatus::Ok) return err;

            for (unsigned copy = 0; copy < fat_copies; ++copy) {
                if (copy == read_copy) continue;
                const size_t off = static_cast<size_t>(copy) * bytes + i;
                auto [value, rerr] = get(off);
                if (rerr != FatStatus::Ok) return rerr;
                if (value != src) {
                    const FatStatus werr = set(off, src);
                    if (werr != FatStatus::Ok) return werr;
                }
            }
        }
        return flush();
    }

    rtl::pair<u16, FatStatus> get_fat(u16 cluster) {
        if (cluster < 2 || cluster > max_cluster)
            throw exception::FAT16{exception::FAT16::Fault::BadCluster, cluster};
        return static_cast<Table *>(this)->read_entry(read_copy, cluster);
    }

    FatStatus set_fat(u16 cluster, u16 value) {
        if (cluster < 2 || cluster > max_cluster)
            throw exception::FAT16{exception::FAT16::Fault::BadCluster, cluster};
        for (unsigned copy = 0; copy < fat_copies; ++copy)
            if (static_cast<Table *>(this)->write_entry(
                    static_cast<u16>(copy), cluster, value) != FatStatus::Ok)
                return FatStatus::IoError;
        return FatStatus::Ok;
    }

    rtl::pair<u16, FatStatus> alloc_cluster() {
        for (u32 cluster = 2; cluster <= max_cluster; ++cluster) {
            auto [value, err] = get_fat(static_cast<u16>(cluster));
            if (err != FatStatus::Ok) return {0, err};
            if (!value) {
                const u16 c = static_cast<u16>(cluster);
                const FatStatus werr = set_fat(c, Table::EOC);
                if (werr != FatStatus::Ok) return {0, werr};
                return {c, FatStatus::Ok};
            }
        }
        return {0, FatStatus::NoSpace};
    }

    FatStatus free_chain(u16 cluster) {
        if (cluster < 2 || cluster > max_cluster)
            throw exception::FAT16{exception::FAT16::Fault::BadChain, cluster};

        class Txn {
            FATTableBase &table;
            rtl::array<rtl::pair<u16, u16>> saved;
            bool committed = false;
            bool finished = false;
        public:
            explicit Txn(FATTableBase &t) : table{t} {}

            void remember(u16 cluster, u16 value) {
                saved.append({cluster, value});
            }

            rtl::array<rtl::pair<u16, u16>> &entries() { return saved; }

            FatStatus rollback() {
                if (finished) return FatStatus::Ok;
                for (auto &e : saved) {
                    const FatStatus err = table.set_fat(e.key, e.value);
                    if (err != FatStatus::Ok) return err;
                }
                finished = true;
                return FatStatus::Ok;
            }

            void commit() { committed = true; finished = true; }
            ~Txn() { if (!committed) { try { rollback(); } catch (...) {} } }
        } txn{*this};

        u16 c = cluster;
        u32 hops = 0;
        while (true) {
            auto [next, err] = get_fat(c);
            if (err != FatStatus::Ok) return err;

            txn.remember(c, next);

            if (next >= Table::EOC) break;
            if (next < 2 || next > max_cluster || next >= Table::RESERVED)
                throw exception::FAT16{exception::FAT16::Fault::BadChain, c};
            c = next;
            if (++hops > max_cluster)
                throw exception::FAT16{exception::FAT16::Fault::BadChain, c};
        }

        // Validation is complete; now release.  Any error restores the old values.
        for (auto &e : txn.entries()) {
            const FatStatus err = set_fat(e.key, 0);
            if (err != FatStatus::Ok) {
                const FatStatus rerr = txn.rollback();
                if (rerr != FatStatus::Ok)
                    throw exception::FAT16{exception::FAT16::Fault::RollbackFailed};
                return err;
            }
        }

        txn.commit();
        return FatStatus::Ok;
    }

    rtl::tuple<u16, u16, FatStatus> grow(u16 &head, unsigned need) {
        u16 last = 0;
        u32 have = 0;
        const u16 original_head = head;

        auto walk = [&](u16 start, u16 &tail_out, u32 &count_out) -> FatStatus {
            if (start < 2) return FatStatus::Ok;
            if (start > max_cluster)
                throw exception::FAT16{exception::FAT16::Fault::BadCluster, start};

            u32 count = 1;
            u16 cur = start;
            u32 hops = 0;
            while (true) {
                auto [next, err] = get_fat(cur);
                if (err != FatStatus::Ok) return err;
                if (next >= Table::EOC) break;
                if (next < 2 || next > max_cluster || next >= Table::RESERVED)
                    throw exception::FAT16{exception::FAT16::Fault::BadChain, cur};
                cur = next;
                ++count;
                if (++hops > max_cluster)
                    throw exception::FAT16{exception::FAT16::Fault::BadChain, cur};
            }
            tail_out = cur;
            count_out = count;
            return FatStatus::Ok;
        };

        FatStatus err = walk(head, last, have);
        if (err != FatStatus::Ok) return {0, 0, err};

        const u16 original_last = last;
        u16 first_new = 0;
        bool committed = false;

        class Txn {
            FATTableBase &table;
            u16 &head;
            u16 original_head;
            u16 original_last;
            u16 &first_new;
            bool &committed;
            bool finished = false;
        public:
            Txn(FATTableBase &t, u16 &h, u16 oh, u16 ol, u16 &fn, bool &c)
            : table{t}, head{h}, original_head{oh}, original_last{ol},
              first_new{fn}, committed{c} {}

            FatStatus rollback() {
                if (finished) return FatStatus::Ok;
                if (first_new) {
                    const FatStatus err = table.free_chain(first_new);
                    if (err != FatStatus::Ok) return err;
                }
                if (original_last) {
                    const FatStatus err = table.set_fat(original_last, Table::EOC);
                    if (err != FatStatus::Ok) return err;
                }
                head = original_head;
                finished = true;
                return FatStatus::Ok;
            }

            void commit() { committed = true; finished = true; }
            ~Txn() { if (!committed) { try { rollback(); } catch (...) {} } }
        } txn{*this, head, original_head, original_last, first_new, committed};

        while (have < need) {
            auto [cluster, aerr] = alloc_cluster();
            if (aerr != FatStatus::Ok) {
                const FatStatus rerr = txn.rollback();
                if (rerr != FatStatus::Ok)
                    throw exception::FAT16{exception::FAT16::Fault::RollbackFailed};
                return {first_new, original_last, aerr};
            }
            if (!first_new) first_new = cluster;

            if (!last) {
                head = cluster;
            } else {
                const FatStatus lerr = set_fat(last, cluster);
                if (lerr != FatStatus::Ok) {
                    set_fat(cluster, 0);
                    const FatStatus rerr = txn.rollback();
                    if (rerr != FatStatus::Ok)
                        throw exception::FAT16{exception::FAT16::Fault::RollbackFailed};
                    return {first_new, original_last, lerr};
                }
            }

            last = cluster;
            ++have;
        }

        txn.commit();
        return {first_new, original_last, FatStatus::Ok};
    }
};

}
