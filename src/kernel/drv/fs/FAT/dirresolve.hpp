#pragma once

#include <global/type.hpp>
#include <global/macro.hpp>
#include <HL/utility>
#include <string>
#include "fat_cluster.hpp"
#include "filename.hpp"
#include "fat_error.hpp"

namespace {

template<typename T>
class DirResolv : public ClusterView<DirResolv<T>> {
protected:
    using ClusterView<DirResolv<T>>::ptr;
    using ClusterView<DirResolv<T>>::get;
    using ClusterView<DirResolv<T>>::set;
    using ClusterView<DirResolv<T>>::dirptr;
    using ClusterView<DirResolv<T>>::dirptr_mut;

    size_t rootdir_sec_start = 0;
    size_t rootdir_sec_num = 0;
    u16 root_entry_num = 0;

    DIR root_entry{};
    DIR scratch_entry{};

    class Cursor {
        DirResolv *dir;
        u16 cluster;
        u32 index = 0;
        u32 cap = 0;
        FatStatus m_error = FatStatus::Ok;

        FatStatus measure() {
            if (cluster == 0) {
                cap = dir->root_entry_num;
                return FatStatus::Ok;
            }
            const u16 limit = dir->cluster_limit();
            if (cluster < 2 || cluster > limit)
                throw exception::FAT16{exception::FAT16::Fault::BadCluster, cluster};

            u32 entries = 0;
            u16 c = cluster;
            u32 hops = 0;

            while (c >= 2 && c <= limit) {
                entries += static_cast<u32>(
                    dir->cluster_size(c) * dir->sector_size() / sizeof(DIR)
                );

                auto [next, err] = dir->get_fat(c);
                if (err != FatStatus::Ok) return err;
                if (next >= dir->eoc()) break;
                if (next < 2 || next > limit)
                    throw exception::FAT16{exception::FAT16::Fault::BadChain, c};
                c = next;
                if (++hops > limit)
                    throw exception::FAT16{exception::FAT16::Fault::BadChain, c};
            }
            cap = entries;
            return FatStatus::Ok;
        }

    public:
        Cursor(DirResolv *d, u16 c): dir{d}, cluster{c} {
            m_error = measure();
        }

        operator bool() const { return m_error == FatStatus::Ok && index < cap; }
        FatStatus error() const { return m_error; }
        u32 index_at() const { return index; }
        u32 capacity() const { return cap; }

        Cursor &operator++() {
            ++index;
            return *this;
        }

        rtl::pair<DIR *, FatStatus> operator*() {
            return dir->dirptr(cluster, index);
        }
    };

    rtl::pair<ifMatch, FatStatus> match_entry(Cursor &cursor, const _83Name &want83,
                                              const LFN &want) {
        auto [entry, err] = *cursor;
        if (err != FatStatus::Ok) return {ifMatch::NotFound, err};

        const u8 head = static_cast<u8>(entry->_8_3FN.name[0]);
        if (head == 0x00) return {ifMatch::End, FatStatus::Ok};
        if (head == 0xE5) {
            ++cursor;
            return {ifMatch::NotFound, FatStatus::Ok};
        }

        if (static_cast<u8>(entry->_8_3FN.attribute) == 0x0F) {
            LFN long_name;

            while (cursor) {
                auto [e, eerr] = *cursor;
                if (eerr != FatStatus::Ok) return {ifMatch::NotFound, eerr};
                if (static_cast<u8>(e->_8_3FN.attribute) != 0x0F) break;
                long_name.feed(e);
                ++cursor;
            }

            if (cursor.error() != FatStatus::Ok)
                return {ifMatch::NotFound, cursor.error()};
            if (!cursor) return {ifMatch::End, FatStatus::Ok};

            auto [sfn, serr] = *cursor;
            if (serr != FatStatus::Ok) return {ifMatch::NotFound, serr};

            const u8 sfn_head = static_cast<u8>(sfn->_8_3FN.name[0]);
            if (sfn_head == 0x00) return {ifMatch::End, FatStatus::Ok};
            if (sfn_head == 0xE5) {
                ++cursor;
                return {ifMatch::NotFound, FatStatus::Ok};
            }

            if (!long_name.empty() &&
                long_name.checksum() == _83Name{sfn}.checksum() &&
                long_name == want)
                return {ifMatch::MatchOne, FatStatus::Ok};

            const _83Name sfn_name{sfn};
            if (sfn_name == want83) return {ifMatch::MatchOne, FatStatus::Ok};

            ++cursor;
            return {ifMatch::NotFound, FatStatus::Ok};
        }

        const _83Name short_name{entry};
        if (short_name == want83) return {ifMatch::MatchOne, FatStatus::Ok};

        ++cursor;
        return {ifMatch::NotFound, FatStatus::Ok};
    }

    rtl::tuple<DIR*, u32, FatStatus> find_dir_entry_at(
        u16 cluster, const String &filename, u32 &index)
    {
        index = 0;

        const _83Name want83{filename};
        const LFN want{filename};
        Cursor cursor{this, cluster};
        if (cursor.error() != FatStatus::Ok)
            return {nullptr, 0, cursor.error()};

        while (cursor) {
            auto [match, err] = match_entry(cursor, want83, want);
            if (err != FatStatus::Ok) return {nullptr, 0, err};

            if (match == ifMatch::MatchOne) {
                index = cursor.index_at();
                auto [p, perr] = dirptr(cluster, index);
                if (perr != FatStatus::Ok) return {nullptr, 0, perr};
                return {p, index, FatStatus::Ok};
            }
            if (match == ifMatch::End) return {nullptr, 0, FatStatus::NotFound};
            // NotFound: match_entry already advanced the cursor.
        }

        if (cursor.error() != FatStatus::Ok)
            return {nullptr, 0, cursor.error()};
        return {nullptr, 0, FatStatus::NotFound};
    }

    rtl::tuple<DIR*, u32, FatStatus> find_dir_entry(
        u16 cluster, const String &filename)
    {
        u32 index = 0;
        return find_dir_entry_at(cluster, filename, index);
    }

    rtl::tuple<u32, bool, FatStatus> find_free_run(
        u16 cluster, u32 need)
    {
        if (!need) return {0, false, FatStatus::InvalidHandle};

        Cursor cursor{this, cluster};
        if (cursor.error() != FatStatus::Ok)
            return {0, false, cursor.error()};

        u32 start = 0;
        u32 run = 0;
        bool tail = false;

        while (cursor) {
            auto [e, err] = *cursor;
            if (err != FatStatus::Ok) return {0, false, err};
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);

            if (head == 0x00 || head == 0xE5) {
                if (!run) start = cursor.index_at();
                if (head == 0x00) tail = true;
                ++run;
                if (run >= need) return {start, tail, FatStatus::Ok};
            } else {
                run = 0;
                tail = false;
            }
            ++cursor;
        }

        if (cursor.error() != FatStatus::Ok)
            return {0, false, cursor.error()};
        return {0, false, FatStatus::NoSpace};
    }

    rtl::pair<bool, FatStatus> dir_is_empty(u16 cluster) {
        if (cluster < 2)
            throw exception::FAT16{exception::FAT16::Fault::BadDirectory, cluster};

        Cursor cursor{this, cluster};
        if (cursor.error() != FatStatus::Ok)
            return {false, cursor.error()};

        while (cursor) {
            auto [e, err] = *cursor;
            if (err != FatStatus::Ok) return {false, err};
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
            if (head == 0x00) return {true, FatStatus::Ok};
            if (head == 0xE5 || head == '.') {
                ++cursor;
                continue;
            }
            return {false, FatStatus::Ok};
        }

        if (cursor.error() != FatStatus::Ok)
            return {false, cursor.error()};
        return {true, FatStatus::Ok};
    }

protected:
    DirResolv() : ClusterView<DirResolv<T>>{} {}
    ~DirResolv() = default;

    void init(size_t rootdir_start, size_t rootdir_size, u16 root_entries,
              unsigned bytes_per_sector, size_t cache_size = 4) {
        rootdir_sec_start = rootdir_start;
        rootdir_sec_num = rootdir_size;
        root_entry_num = root_entries;

        root_entry = DIR{};
        root_entry._8_3FN.attribute.dir = 1;
        root_entry._8_3FN.first_cluster_low = 0;

        ClusterView<DirResolv<T>>::init(cache_size, bytes_per_sector);
    }

    rtl::tuple<DIR*, u16, u16, FatStatus> resolv_dir(
        String path, u16 &dir_cluster, u16 &dir_index)
    {
        dir_cluster = 0;
        dir_index = 0;

        Path cursor{rtl::move(path)};
        if (!cursor) return {&root_entry, 0, 0, FatStatus::Ok};

        String seg = *cursor;
        ++cursor;

        u16 current = 0;
        u16 parents[128];
        unsigned depth = 0;

        auto target = [&]() -> rtl::tuple<DIR*, u16, u16, FatStatus> {
            if (current == 0)
                return {&root_entry, 0, 0, FatStatus::Ok};

            u8 *raw = reinterpret_cast<u8 *>(&scratch_entry);
            for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;
            scratch_entry._8_3FN.attribute.dir = 1;
            scratch_entry._8_3FN.first_cluster_low = current;
            return {&scratch_entry, 0, 0, FatStatus::Ok};
        };

        while (true) {
            const bool more = static_cast<bool>(cursor);

            if (seg == ".") {
                if (!more) return target();
            } else if (seg == "..") {
                current = depth ? parents[--depth] : 0;
                if (!more) return target();
            } else {
                u32 index = 0;
                auto [entry, idx, err] = find_dir_entry_at(current, seg, index);
                if (err == FatStatus::NotFound)
                    return {nullptr, 0, 0, FatStatus::NotFound};
                if (err != FatStatus::Ok)
                    return {nullptr, 0, 0, err};

                const bool is_dir = entry->_8_3FN.attribute.dir;
                const u16 first = entry->_8_3FN.first_cluster_low;

                if (!more) {
                    if (is_dir && first < 2)
                        throw exception::FAT16{exception::FAT16::Fault::BadDirectory, first};
                    if (idx > 0xFFFF)
                        return {nullptr, 0, 0, FatStatus::IndexTooLarge};
                    dir_cluster = current;
                    dir_index = static_cast<u16>(idx);
                    return {entry, current, static_cast<u16>(idx), FatStatus::Ok};
                }

                if (!is_dir) return {nullptr, 0, 0, FatStatus::NotDirectory};
                if (first < 2)
                    throw exception::FAT16{exception::FAT16::Fault::BadDirectory, first};
                if (depth >= 128)
                    return {nullptr, 0, 0, FatStatus::PathTooDeep};

                parents[depth++] = current;
                current = first;
            }

            if (more) {
                seg = *cursor;
                ++cursor;
            }
        }
    }

    rtl::tuple<DIR*, u16, u16, FatStatus> resolv_dir(String path) {
        u16 cluster = 0;
        u16 index = 0;
        return resolv_dir(rtl::move(path), cluster, index);
    }

public:
    inline unsigned disk_read(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_read(b, s, c); }
    inline unsigned disk_write(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_write(b, s, c); }
    inline u32 cluster_to_sector(u16 c) {
        if (c == 0) return rootdir_sec_start;
        if (c == 1) return (u32)-1;
        return static_cast<T *>(this)->cluster_to_sector(c);
    }
    inline size_t cluster_size(u16 c) {
        if (c == 0) return rootdir_sec_num;
        if (c == 1) return 0;
        return static_cast<T *>(this)->cluster_size();
    }
    inline u16 cluster_limit() { return static_cast<T *>(this)->cluster_limit(); }
    inline u16 eoc() { return static_cast<T *>(this)->eoc(); }
    inline rtl::pair<u16, FatStatus> get_fat(u16 cluster) {
        return static_cast<T *>(this)->get_fat(cluster);
    }
    inline rtl::tuple<u16, u16, FatStatus> grow(u16 &head, unsigned need) {
        return static_cast<T *>(this)->grow(head, need);
    }
};

}
