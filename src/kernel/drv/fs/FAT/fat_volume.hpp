#pragma once

#include <global/type.hpp>
#include <global/macro.hpp>
#include <global/new.hpp>
#include <HL/array>
#include <HL/utility>
#include <string>
#include <utility>
#include <stdio>
#include <interface/knlobj/knlobj.hpp>
#include <interface/srvdev/cluster.hpp>
#include "fat_geometry.hpp"
#include "fat_table.hpp"
#include "dirresolve.hpp"
#include "filename.hpp"

namespace {

template<typename T, template<typename> class Table>
class FATVolume : public Cluster, public Table<T>, public DirResolv<T> {
    using Base = Table<T>;
    using Dir = DirResolv<T>;

public:
    using Base::get_fat;
    using Base::grow;
    using Base::alloc_cluster;
    using Base::free_chain;
    using Base::set_fat;

protected:
    using Dir::chain;
    using Dir::dirptr;
    using Dir::dirptr_mut;
    using Dir::find_dir_entry;
    using Dir::find_dir_entry_at;
    using Dir::find_free_entry;
    using Dir::dir_is_empty;
    using Dir::resolv_dir;

private:
    static constexpr size_t data_cache_sectors = 16;

    LogicalDisk *part;
    unsigned bps;
    unsigned spc;
    u32 first_data;

public:
    FATVolume(LogicalDisk *part_init, const FatGeometry &geo)
    : Cluster{}, Base{part_init, geo}, Dir{}, part{part_init},
      bps{geo.bps}, spc{geo.spc}, first_data{geo.first_data} {
        Dir::init(geo.root_start, geo.root_sectors, static_cast<u16>(geo.root_entries),
                  geo.bps, data_cache_sectors);
    }

    u16 cluster_limit() { return Base::cluster_limit(); }
    u16 eoc() { return Table<T>::EOC; }
    size_t cluster_size() { return spc; }
    u32 cluster_to_sector(u16 cluster) {
        if (cluster < 2 || cluster > cluster_limit()) return (u32)-1;
        return first_data + (cluster - 2) * spc;
    }

    unsigned disk_read(void *buf, unsigned sector, unsigned count) {
        const unsigned ratio = bps / 512;
        const unsigned expected = count * bps;
        const unsigned re = part->read(buf, sector * ratio, 0, count * ratio);
        if (re == (unsigned)-1 || re != expected) return (unsigned)-1;
        return re;
    }
    unsigned disk_write(void *buf, unsigned sector, unsigned count) {
        const unsigned ratio = bps / 512;
        const unsigned expected = count * bps;
        const unsigned re = part->write(buf, sector * ratio, 0, count * ratio);
        if (re == (unsigned)-1 || re != expected) return (unsigned)-1;
        return re;
    }

    unsigned create(String path, u32 attr) override {
        Path cursor{rtl::move(path)};
        if (!cursor) return (unsigned)-1;

        String seg = *cursor;
        ++cursor;

        u16 current = 0;
        u16 parents[128];
        unsigned depth = 0;

        while (true) {
            const bool more = static_cast<bool>(cursor);

            if (seg == ".") {
                if (!more) return (unsigned)-1;
            } else if (seg == "..") {
                if (!more) return (unsigned)-1;
                current = depth ? parents[--depth] : 0;
            } else {
                if (!more)
                    return new_entry(current, seg, attr, nullptr) ? 0 : (unsigned)-1;

                auto [entry, err] = find_dir_entry(current, seg);
                if (err == ifMatch::MatchOne) {
                    if (!entry->_8_3FN.attribute.dir) return (unsigned)-1;
                    const u16 first = entry->_8_3FN.first_cluster_low;
                    if (first < 2) return (unsigned)-1;
                    if (depth >= 128) return (unsigned)-1;
                    parents[depth++] = current;
                    current = first;
                } else if (err == ifMatch::NotFound) {
                    u16 made = 0;
                    if (!new_entry(current, seg, attr_directory, &made)) return (unsigned)-1;
                    if (depth >= 128) return (unsigned)-1;
                    parents[depth++] = current;
                    current = made;
                } else {
                    return (unsigned)-1;
                }
            }

            if (more) {
                seg = *cursor;
                ++cursor;
            }
        }
    }

    unsigned delet(String path) override {
        Path cursor{rtl::move(path)};
        if (!cursor) return (unsigned)-1;

        String seg = *cursor;
        ++cursor;

        u16 current = 0;
        u16 parents[128];
        unsigned depth = 0;

        while (true) {
            const bool more = static_cast<bool>(cursor);

            if (seg == "." || seg == "..") {
                if (!more) return (unsigned)-1;
                if (seg == "..") current = depth ? parents[--depth] : 0;
            } else if (more) {
                auto [entry, err] = find_dir_entry(current, seg);
                if (err != ifMatch::MatchOne) return (unsigned)-1;
                if (!entry->_8_3FN.attribute.dir) return (unsigned)-1;
                const u16 first = entry->_8_3FN.first_cluster_low;
                if (first < 2) return (unsigned)-1;
                if (depth >= 128) return (unsigned)-1;
                parents[depth++] = current;
                current = first;
            } else {
                u32 index = 0;
                auto [entry, err] = find_dir_entry_at(current, seg, index);
                if (err != ifMatch::MatchOne) return (unsigned)-1;

                const u8 attr = static_cast<u8>(entry->_8_3FN.attribute);
                if (attr & 0x08) return (unsigned)-1;
                if (attr & 0x01) return (unsigned)-1;

                const u16 first = entry->_8_3FN.first_cluster_low;
                const u8 sfn_sum = _83Name{entry}.checksum();
                if (attr & attr_directory) {
                    if (first < 2 || !dir_is_empty(first)) return (unsigned)-1;
                } else {
                    if (first == 1 || (first && first > cluster_limit())) return (unsigned)-1;
                }

                u32 i = index;
                while (i > 0) {
                    --i;
                    auto [lfn, lerr] = dirptr(current, i);
                    if (lerr) break;
                    const u8 head = static_cast<u8>(lfn->_8_3FN.name[0]);
                    if (head == 0xE5) break;
                    if (static_cast<u8>(lfn->_8_3FN.attribute) != 0x0F) break;
                    if (lfn->LFN.checksum != sfn_sum) break;

                    auto [mut, merr] = dirptr_mut(current, i);
                    if (merr) break;
                    mut->_8_3FN.name[0] = 0xE5;
                }

                auto [m, merr] = dirptr_mut(current, index);
                if (merr) return (unsigned)-1;
                m->_8_3FN.name[0] = 0xE5;

                if (first >= 2 && !free_chain(first)) return (unsigned)-1;
                return 0;
            }

            if (more) {
                seg = *cursor;
                ++cursor;
            }
        }
    }

    unsigned open(String filename) override {
        u16 dir_cluster = 0;
        u16 dir_index = 0;
        auto [entry, err] = resolv_dir(filename, dir_cluster, dir_index);

        switch (err) {
        case DirResolvException::NoException: {
            const u8 attr = static_cast<u8>(entry->_8_3FN.attribute);
            if (attr & 0x08) return (unsigned)-1;

            const bool is_dir = attr & attr_directory;
            auto *fi = new FileInfo{
                DiskInfo{
                    .su_start {entry->_8_3FN.first_cluster_low},
                    .su_num {is_dir ? u64{0} : u64{entry->_8_3FN.file_size}},
                    .su_size {1}
                },
                filename, entry->_8_3FN.Creation_Date,
                entry->_8_3FN.Creation_time_in_hour_minute_second,
                entry->_8_3FN.Last_modification_date,
                entry->_8_3FN.Last_modification_time,
                entry->_8_3FN.Last_access_Date,
                entry->_8_3FN.attribute, 0
            };
            fi->attr = attr;
            fi->dir_cluster = dir_cluster;
            fi->dir_index = dir_index;
            return reinterpret_cast<unsigned>(fi);
        } break;
        case DirResolvException::AsDirectoryFailed:
            return (unsigned)-2;
        case DirResolvException::FindFileFailed:
        case DirResolvException::ClusterMissFault:
        case DirResolvException::DirBrokenFault:
        default:
            return (unsigned)-1;
        }
    }

    unsigned close(unsigned h) override {
        if (h) delete reinterpret_cast<FileInfo *>(h);
        return 0;
    }

    HotFunc unsigned read(void *buf, unsigned h, unsigned byte, unsigned count) override {
        auto *fi = reinterpret_cast<FileInfo *>(h);
        if (!fi) return (unsigned)-1;
        if (fi->attr & Cluster::attr_directory) return (unsigned)-1;
        if (!buf && count) return (unsigned)-1;

        const unsigned file_size = static_cast<unsigned>(fi->su_num);
        if (byte >= file_size) return 0;
        if (count > file_size - byte) count = file_size - byte;

        const u16 head = static_cast<u16>(fi->su_start);
        if (head < 2) return (unsigned)-1;

        const auto file = chain(head);
        if (file.bad()) return (unsigned)-1;

        u8 *dst = static_cast<u8 *>(buf);
        for (unsigned i = 0; i < count; ++i) dst[i] = file[byte + i];
        if (file.bad()) return (unsigned)-1;

        return count;
    }

    HotFunc unsigned write(void *buf, unsigned h, unsigned byte, unsigned count) override {
        auto *fi = reinterpret_cast<FileInfo *>(h);
        if (!fi || !buf || !count) return count ? (unsigned)-1 : 0;
        if (fi->attr & (Cluster::attr_directory | Cluster::attr_read_only)) return (unsigned)-1;

        const unsigned end = byte + count;
        if (end < byte) return (unsigned)-1;

        const unsigned size = static_cast<unsigned>(fi->su_num);
        const u16 head = static_cast<u16>(fi->su_start);
        if (head == 1 || (head && head > cluster_limit())) return (unsigned)-1;
        if (size && head < 2) return (unsigned)-1;

        auto file = chain(head);
        if (file.bad()) return (unsigned)-1;
        if (end > size && !file.ensure(end)) return (unsigned)-1;

        for (unsigned i = size; i < byte; ++i) file[i] = 0;

        const u8 *src = static_cast<const u8 *>(buf);
        for (unsigned i = 0; i < count; ++i) file[byte + i] = src[i];
        if (file.bad()) return (unsigned)-1;

        auto [entry, err] = dirptr_mut(fi->dir_cluster, fi->dir_index);
        if (err) return (unsigned)-1;

        entry->_8_3FN.attribute.archive = 1;
        entry->_8_3FN.first_cluster_low = file.first();
        entry->_8_3FN.first_cluster_high = 0;
        if (end > size) {
            fi->su_num = u64{end};
            fi->su_start = file.first();
            entry->_8_3FN.file_size = end;
        }

        return count;
    }

    HotFunc Cluster::EntryList list(unsigned h) override {
        auto *fi = reinterpret_cast<FileInfo *>(h);
        if (!fi) return Cluster::EntryList{};

        rtl::array<entry> scan;
        scan.append({fi->name, static_cast<size_t>(fi->su_num), fi->attr});

        if (fi->attr & Cluster::attr_directory) {
            const u16 first = static_cast<u16>(fi->su_start);
            typename Dir::Cursor cursor{this, first};
            LFN long_name;

            while (cursor) {
                auto [e, err] = *cursor;
                if (err) break;

                const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
                if (head == 0x00) break;
                if (head == '.' || head == 0xE5) {
                    long_name.reset();
                    ++cursor;
                    continue;
                }

                const u8 raw_attr = static_cast<u8>(e->_8_3FN.attribute);
                if (raw_attr == 0x0F) {
                    long_name.feed(e);
                    ++cursor;
                    continue;
                }
                if (raw_attr & 0x08) {
                    long_name.reset();
                    ++cursor;
                    continue;
                }

                String name = static_cast<String>(_83Name{e, true});
                if (!long_name.empty() && long_name.checksum() == _83Name{e}.checksum())
                    name = static_cast<String>(long_name);

                scan.append({
                    rtl::move(name),
                    (raw_attr & 0x10) ? 0u : e->_8_3FN.file_size,
                    static_cast<u32>(raw_attr)
                });

                long_name.reset();
                ++cursor;
            }
        }

        Cluster::EntryList out{scan.size()};
        for (auto &e : scan) out.append(rtl::move(e));
        return out;
    }

    unsigned control(unsigned cmd_id, String param, void *, unsigned) override {
        switch (cmd_id) {
        case 0:
            set_filesystem_name(param.c_str());
            return 0;
        default:
            return 0;
        }
    }

    void status() override {}

    void *mmap(unsigned h, void *nice_address) override {
        auto *fip = reinterpret_cast<FileInfo *>(h);
        if (!fip) return nullptr;
        auto file_size = fip->su_num;
        if (nice_address) {
            // I not care [doge]
        }
        auto *buf = new u8[file_size];
        const auto bytes_read = read(buf, h, 0, static_cast<unsigned>(file_size));
        if (bytes_read != file_size) {
            delete[] buf;
            return nullptr;
        }
        return buf;
    }

private:
    bool new_entry(u16 parent, const String &name, u32 attr, u16 *out_cluster) {
        const _83Name fname{name};
        if (!fname.valid()) return false;
        if (attr & ~0x3Fu) return false;
        if (attr & 0x08) return false;

        auto [exist, eerr] = find_dir_entry(parent, name);
        if (eerr != ifMatch::NotFound) return false;

        u32 slot = 0;
        bool tail = false;
        if (!find_free_entry(parent, slot, tail)) return false;

        u16 cluster = 0;
        if (attr & attr_directory) {
            auto [c, cerr] = alloc_cluster();
            if (cerr) return false;
            cluster = c;

            auto dir = chain(cluster);
            if (dir.bad() || !dir.size()) {
                free_chain(cluster);
                return false;
            }
            for (u32 i = 0; i < dir.size(); ++i) dir[i] = 0;

            auto [dot, derr] = dirptr_mut(cluster, 0);
            if (derr) { free_chain(cluster); return false; }
            u8 *dot_raw = reinterpret_cast<u8 *>(dot);
            for (unsigned i = 0; i < sizeof(DIR); ++i) dot_raw[i] = 0;
            for (unsigned i = 0; i < 8; ++i) dot->_8_3FN.name[i] = ' ';
            for (unsigned i = 0; i < 3; ++i) dot->_8_3FN.ext[i] = ' ';
            dot->_8_3FN.name[0] = '.';
            dot->_8_3FN.attribute.dir = 1;
            dot->_8_3FN.first_cluster_low = cluster;

            auto [dotdot, dderr] = dirptr_mut(cluster, 1);
            if (dderr) { free_chain(cluster); return false; }
            u8 *dotdot_raw = reinterpret_cast<u8 *>(dotdot);
            for (unsigned i = 0; i < sizeof(DIR); ++i) dotdot_raw[i] = 0;
            for (unsigned i = 0; i < 8; ++i) dotdot->_8_3FN.name[i] = ' ';
            for (unsigned i = 0; i < 3; ++i) dotdot->_8_3FN.ext[i] = ' ';
            dotdot->_8_3FN.name[0] = '.';
            dotdot->_8_3FN.name[1] = '.';
            dotdot->_8_3FN.attribute.dir = 1;
            dotdot->_8_3FN.first_cluster_low = (parent >= 2) ? parent : 0;
        }

        auto [entry, werr] = dirptr_mut(parent, slot);
        if (werr) {
            if (cluster) free_chain(cluster);
            return false;
        }

        u8 *raw = reinterpret_cast<u8 *>(entry);
        for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;

        for (unsigned i = 0; i < 8; ++i) entry->_8_3FN.name[i] = fname.raw()[i];
        for (unsigned i = 0; i < 3; ++i) entry->_8_3FN.ext[i] = fname.raw()[8 + i];
        const u8 attr_byte = static_cast<u8>(attr) |
            ((attr & attr_directory) ? 0x00 : 0x20);
        *reinterpret_cast<u8 *>(&entry->_8_3FN.attribute) = attr_byte;
        entry->_8_3FN.re_ = fname.nt_flags();
        entry->_8_3FN.first_cluster_low = cluster;
        entry->_8_3FN.first_cluster_high = 0;
        entry->_8_3FN.file_size = 0;

        if (tail) {
            auto [next, nerr] = dirptr_mut(parent, slot + 1);
            if (!nerr) next->_8_3FN.name[0] = 0;
        }

        if (out_cluster) *out_cluster = cluster;
        return true;
    }

    void set_filesystem_name(char *) {}
};

}
