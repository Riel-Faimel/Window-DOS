#pragma once

#include <global/type.hpp>
#include <global/macro.hpp>
#include <HL/utility>
#include <string>
#include "fat_cluster.hpp"
#include "filename.hpp"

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
        u32 index;
        u32 cap;
        bool m_bad = false;

        u32 measure() {
            if (cluster == 0) return dir->root_entry_num;
            const u16 limit = dir->cluster_limit();
            if (cluster < 2 || cluster > limit) { m_bad = true; return 0; }

            u32 entries = 0;
            u16 c = cluster;
            u32 hops = 0;

            while (c >= 2 && c <= limit) {
                entries += static_cast<u32>(
                    dir->cluster_size(c) * dir->sector_size() / sizeof(DIR)
                );

                auto [next, err] = dir->get_fat(c);
                if (err) { m_bad = true; return 0; }
                if (next >= dir->eoc()) break;
                if (next < 2 || next > limit) { m_bad = true; return 0; }
                c = next;
                if (++hops > limit) { m_bad = true; return 0; }
            }
            return entries;
        }

    public:
        Cursor(DirResolv *d, u16 c): dir{d}, cluster{c}, index{0}, cap{0} {
            cap = measure();
        }

        operator bool() const { return !m_bad && index < cap; }
        bool bad() const { return m_bad; }
        u32 index_at() const { return index; }
        u32 capacity() const { return cap; }

        Cursor &operator++() {
            ++index;
            return *this;
        }

        rtl::pair<DIR *, bool> operator*() {
            return dir->dirptr(cluster, index);
        }
    };

    ifMatch match_entry(Cursor &cursor, const _83Name &want83, const LFN &want) {
        auto [entry, err] = *cursor;
        if (err) return ifMatch::BrokenDir;

        const u8 head = static_cast<u8>(entry->_8_3FN.name[0]);
        if (head == 0x00) return ifMatch::End;
        if (head == 0xE5) {
            ++cursor;
            return ifMatch::NotFound;
        }

        if (static_cast<u8>(entry->_8_3FN.attribute) == 0x0F) {
            LFN long_name;

            while (cursor) {
                auto [e, eerr] = *cursor;
                if (eerr) return ifMatch::BrokenDir;
                if (static_cast<u8>(e->_8_3FN.attribute) != 0x0F) break;
                long_name.feed(e);
                ++cursor;
            }

            if (!cursor) return ifMatch::End;

            auto [sfn, serr] = *cursor;
            if (serr) return ifMatch::BrokenDir;

            const u8 sfn_head = static_cast<u8>(sfn->_8_3FN.name[0]);
            if (sfn_head == 0x00) return ifMatch::End;
            if (sfn_head == 0xE5) {
                ++cursor;
                return ifMatch::NotFound;
            }

            if (!long_name.empty() &&
                long_name.checksum() == _83Name{sfn}.checksum() &&
                long_name == want)
                return ifMatch::MatchOne;

            const _83Name sfn_name{sfn};
            if (sfn_name == want83) return ifMatch::MatchOne;

            ++cursor;
            return ifMatch::NotFound;
        }

        const _83Name short_name{entry};
        if (short_name == want83) return ifMatch::MatchOne;

        ++cursor;
        return ifMatch::NotFound;
    }

    rtl::pair<DIR*, ifMatch> find_dir_entry_at(u16 cluster, const String &filename, u32 &index) {
        index = 0;

        const _83Name want83{filename};
        const LFN want{filename};
        Cursor cursor{this, cluster};
        if (cursor.bad()) return {nullptr, ifMatch::NoCluster};

        while (cursor) {
            switch (match_entry(cursor, want83, want)) {
            case ifMatch::MatchOne: {
                index = cursor.index_at();
                auto [p, err] = dirptr(cluster, index);
                if (err) return {p, ifMatch::NoCluster};
                return {p, ifMatch::MatchOne};
            }
            case ifMatch::NotFound:
                break;
            case ifMatch::End:
                return {nullptr, ifMatch::NotFound};
            case ifMatch::BrokenDir:
                return {nullptr, ifMatch::BrokenDir};
            case ifMatch::NoCluster:
            default:
                return {nullptr, ifMatch::NoCluster};
            }
        }
        return {nullptr, ifMatch::NotFound};
    }

    rtl::pair<DIR*, ifMatch> find_dir_entry(u16 cluster, const String &filename) {
        u32 index = 0;
        return find_dir_entry_at(cluster, filename, index);
    }

    bool find_free_entry(u16 cluster, u32 &slot, bool &tail) {
        tail = false;
        Cursor cursor{this, cluster};
        if (cursor.bad()) return false;

        while (cursor) {
            auto [e, err] = *cursor;
            if (err) return false;
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
            if (head == 0x00) {
                slot = cursor.index_at();
                tail = true;
                return true;
            }
            if (head == 0xE5) {
                slot = cursor.index_at();
                return true;
            }
            ++cursor;
        }
        return false;
    }

    bool dir_is_empty(u16 cluster) {
        if (cluster < 2) return false;

        Cursor cursor{this, cluster};
        if (cursor.bad()) return false;

        while (cursor) {
            auto [e, err] = *cursor;
            if (err) return false;
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
            if (head == 0x00) return true;
            if (head == 0xE5 || head == '.') {
                ++cursor;
                continue;
            }
            return false;
        }
        return true;
    }

protected:
    DirResolv() : ClusterView<DirResolv<T>>{} {}
    ~DirResolv(){}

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

    rtl::pair<DIR*, DirResolvException> resolv_dir(String path, u16 &dir_cluster, u16 &dir_index) {
        dir_cluster = 0;
        dir_index = 0;

        Path cursor{rtl::move(path)};
        if (!cursor) return {&root_entry, DirResolvException::NoException};

        String seg = *cursor;
        ++cursor;

        u16 current = 0;
        u16 parents[128];
        unsigned depth = 0;

        auto target = [&]() -> rtl::pair<DIR*, DirResolvException> {
            if (current == 0) return {&root_entry, DirResolvException::NoException};

            u8 *raw = reinterpret_cast<u8 *>(&scratch_entry);
            for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;
            scratch_entry._8_3FN.attribute.dir = 1;
            scratch_entry._8_3FN.first_cluster_low = current;
            return {&scratch_entry, DirResolvException::NoException};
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
                auto [entry, err] = find_dir_entry_at(current, seg, index);
                if (err == ifMatch::NotFound)
                    return {nullptr, DirResolvException::FindFileFailed};
                if (err != ifMatch::MatchOne)
                    return {nullptr, DirResolvException::ClusterMissFault};

                const bool is_dir = entry->_8_3FN.attribute.dir;
                const u16 first = entry->_8_3FN.first_cluster_low;

                if (!more) {
                    if (is_dir && first < 2)
                        return {nullptr, DirResolvException::ClusterMissFault};
                    if (index > 0xFFFF)
                        return {nullptr, DirResolvException::DirBrokenFault};
                    dir_cluster = current;
                    dir_index = static_cast<u16>(index);
                    return {entry, DirResolvException::NoException};
                }

                if (!is_dir || first < 2)
                    return {nullptr, DirResolvException::AsDirectoryFailed};
                if (depth >= 128)
                    return {nullptr, DirResolvException::DirBrokenFault};

                parents[depth++] = current;
                current = first;
            }

            if (more) {
                seg = *cursor;
                ++cursor;
            }
        }
    }

    rtl::pair<DIR*, DirResolvException> resolv_dir(String path) {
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
    inline rtl::pair<u16, bool> get_fat(u16 cluster) { return static_cast<T *>(this)->get_fat(cluster); }
    inline bool grow(u16 &head, unsigned need) { return static_cast<T *>(this)->grow(head, need); }
};

}
