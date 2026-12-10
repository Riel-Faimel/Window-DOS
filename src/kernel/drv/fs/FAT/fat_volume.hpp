#pragma once

#include <global/type.hpp>
#include <global/macro.hpp>
#include <global/new.hpp>
#include <HL/array>
#include <HL/utility>
#include <string>
#include <interface/knlobj/knlobj.hpp>
#include <interface/srvdev/cluster.hpp>
#include "fat_geometry.hpp"
#include "fat_table.hpp"
#include "dirresolve.hpp"
#include "filename.hpp"
#include "fat_error.hpp"

namespace {

// FAT date/time fields: 2026-01-01 12:00:00.  The kernel has no wall clock yet,
// but Dir_WrtDate/Dir_WrtTime must not be zero for Windows to accept a freshly
// created directory.
constexpr u16 fat_default_date = 0x5C21;
constexpr u16 fat_default_time = 0x6000;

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
    using Dir::find_free_run;
    using Dir::dir_is_empty;
    using Dir::resolv_dir;

private:
    static constexpr size_t data_cache_sectors = 16;

    struct CreatedEntry {
        u16 parent = 0;
        u32 slot = 0;
        u8 lfn_count = 0;
        u16 cluster = 0;
        u8 old_heads[22] = {};
        u8 tail_old = 0;
        bool tail = false;
    };

    LogicalDisk *part;
    unsigned bps;
    unsigned spc;
    u32 first_data;
    bool m_dirty = false;

    [[noreturn]] void raise(FatStatus status) {
        if (status == FatStatus::Ok) status = FatStatus::NotSupported;
        throw exception::CDMMod{fat_common_code(status)};
    }

    [[noreturn]] void raise_fault(exception::FAT16::Fault fault,
                                  u16 cluster = 0, u32 index = 0) {
        throw exception::FAT16{fault, cluster, index};
    }

    FatStatus restore_created(const CreatedEntry &e, bool free_cluster) {
        for (unsigned i = 0; i <= e.lfn_count; ++i) {
            auto [entry, err] = dirptr_mut(e.parent, e.slot + i);
            if (err != FatStatus::Ok) return err;
            entry->_8_3FN.name[0] = static_cast<char>(e.old_heads[i]);
        }
        if (e.tail) {
            auto [entry, err] = dirptr_mut(e.parent, e.slot + e.lfn_count + 1);
            if (err != FatStatus::Ok) return err;
            entry->_8_3FN.name[0] = static_cast<char>(e.tail_old);
        }
        if (free_cluster && e.cluster >= 2) {
            const FatStatus err = free_chain(e.cluster);
            if (err != FatStatus::Ok) return err;
        }
        return FatStatus::Ok;
    }

public:
    FATVolume(LogicalDisk *part_init, const FatGeometry &geo)
    : Cluster{}, Base{part_init, geo}, Dir{}, part{part_init},
      bps{geo.bps}, spc{geo.spc}, first_data{geo.first_data} {
        Dir::init(geo.root_start, geo.root_sectors, static_cast<u16>(geo.root_entries),
                  geo.bps, data_cache_sectors);

        FatStatus err = mark_dirty();
        if (err == FatStatus::Ok) err = Base::repair_copies();
        if (err == FatStatus::Ok) err = flush();
        if (err != FatStatus::Ok) raise(err);
    }

    u16 cluster_limit() { return Base::cluster_limit(); }
    u16 eoc() { return Table<T>::EOC; }

    FatStatus flush() {
        FatStatus err = Base::flush();
        if (err != FatStatus::Ok) return err;
        err = Dir::flush();
        if (err != FatStatus::Ok) return err;
        if (!m_dirty) return FatStatus::Ok;

        auto [value, rerr] = Base::get_reserved(1);
        if (rerr != FatStatus::Ok) return rerr;
        value |= Table<T>::CLEAN;
        err = Base::set_reserved(1, value);
        if (err != FatStatus::Ok) return err;
        err = Base::flush();
        if (err != FatStatus::Ok) return err;
        m_dirty = false;
        return FatStatus::Ok;
    }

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
        if (!cursor) raise(FatStatus::InvalidPath);

        class Txn {
            FATVolume &fs;
            rtl::array<CreatedEntry> made;
            bool committed = false;
            bool finished = false;
        public:
            explicit Txn(FATVolume &f) : fs{f} {}
            void add(const CreatedEntry &e) { made.append(e); }

            FatStatus rollback() {
                if (finished) return FatStatus::Ok;
                for (size_t i = made.size(); i > 0; --i) {
                    const FatStatus err = fs.restore_created(made[i - 1], true);
                    if (err != FatStatus::Ok) return err;
                }
                finished = true;
                return FatStatus::Ok;
            }

            void commit() { committed = true; finished = true; }
            ~Txn() { if (!committed) { try { rollback(); } catch (...) {} } }
        } txn{*this};

        auto fail = [&](FatStatus status) -> void {
            const FatStatus rerr = txn.rollback();
            if (rerr != FatStatus::Ok) raise_fault(exception::FAT16::Fault::RollbackFailed);
            raise(status);
        };

        String seg = *cursor;
        ++cursor;

        u16 current = 0;
        u16 parents[128];
        unsigned depth = 0;

        while (true) {
            const bool more = static_cast<bool>(cursor);

            if (seg == ".") {
                if (!more) fail(FatStatus::InvalidPath);
            } else if (seg == "..") {
                if (!more) fail(FatStatus::InvalidPath);
                current = depth ? parents[--depth] : 0;
            } else {
                if (!more) {
                    auto [made, err] = new_entry(current, seg, attr);
                    if (err != FatStatus::Ok) fail(err);
                    txn.add(made);
                    txn.commit();
                    return 0;
                }

                auto [entry, index, err] = find_dir_entry(current, seg);
                if (err == FatStatus::Ok) {
                    if (!entry->_8_3FN.attribute.dir) fail(FatStatus::NotDirectory);
                    const u16 first = entry->_8_3FN.first_cluster_low;
                    if (first < 2)
                        raise_fault(exception::FAT16::Fault::BadDirectory, first);
                    if (depth >= 128) fail(FatStatus::PathTooDeep);
                    parents[depth++] = current;
                    current = first;
                } else if (err == FatStatus::NotFound) {
                    auto [made, nerr] = new_entry(current, seg, attr_directory);
                    if (nerr != FatStatus::Ok) fail(nerr);
                    txn.add(made);
                    if (depth >= 128) fail(FatStatus::PathTooDeep);
                    parents[depth++] = current;
                    current = made.cluster;
                } else {
                    fail(err);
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
        if (!cursor) raise(FatStatus::InvalidPath);

        class Txn {
            FATVolume &fs;
            u16 parent = 0;
            u32 sfn_slot = 0;
            u8 sfn_old = 0;
            u32 lfn_slot[20] = {};
            u8 lfn_old[20] = {};
            unsigned lfn_count = 0;
            bool active = false;
            bool committed = false;
            bool finished = false;

            FatStatus restore() {
                if (!active || finished) return FatStatus::Ok;
                for (unsigned i = 0; i < lfn_count; ++i) {
                    auto [entry, err] = fs.dirptr_mut(parent, lfn_slot[i]);
                    if (err != FatStatus::Ok) return err;
                    entry->_8_3FN.name[0] = static_cast<char>(lfn_old[i]);
                }
                auto [entry, err] = fs.dirptr_mut(parent, sfn_slot);
                if (err != FatStatus::Ok) return err;
                entry->_8_3FN.name[0] = static_cast<char>(sfn_old);
                active = false;
                finished = true;
                return FatStatus::Ok;
            }
        public:
            explicit Txn(FATVolume &f) : fs{f} {}

            void arm(u16 p, u32 sfn) {
                parent = p;
                sfn_slot = sfn;
                auto [entry, err] = fs.dirptr(p, sfn);
                if (err != FatStatus::Ok) throw exception::FAT16{exception::FAT16::Fault::BadIndex};
                sfn_old = static_cast<u8>(entry->_8_3FN.name[0]);
                active = true;
            }

            void remember_lfn(u32 slot, u8 old) {
                if (lfn_count >= 20) return;
                lfn_slot[lfn_count] = slot;
                lfn_old[lfn_count] = old;
                ++lfn_count;
            }

            FatStatus rollback() { return restore(); }
            void commit() { committed = true; finished = true; }
            ~Txn() { if (!committed) { try { restore(); } catch (...) {} } }
        } txn{*this};

        String seg = *cursor;
        ++cursor;

        u16 current = 0;
        u16 parents[128];
        unsigned depth = 0;

        while (true) {
            const bool more = static_cast<bool>(cursor);

            if (seg == "." || seg == "..") {
                if (!more) raise(FatStatus::InvalidPath);
                if (seg == "..") current = depth ? parents[--depth] : 0;
            } else if (more) {
                auto [entry, index, err] = find_dir_entry(current, seg);
                if (err != FatStatus::Ok) raise(err);
                if (!entry->_8_3FN.attribute.dir) raise(FatStatus::NotDirectory);
                const u16 first = entry->_8_3FN.first_cluster_low;
                if (first < 2) raise_fault(exception::FAT16::Fault::BadDirectory, first);
                if (depth >= 128) raise(FatStatus::PathTooDeep);
                parents[depth++] = current;
                current = first;
            } else {
                u32 index = 0;
                auto [entry, idx, err] = find_dir_entry_at(current, seg, index);
                if (err != FatStatus::Ok) raise(err);

                const u8 attr = static_cast<u8>(entry->_8_3FN.attribute);
                if (attr & 0x08) raise_fault(exception::FAT16::Fault::VolumeLabel);
                if (attr & 0x01) raise(FatStatus::ReadOnly);

                const u16 first = entry->_8_3FN.first_cluster_low;
                const u8 sfn_sum = _83Name{entry}.checksum();
                if (attr & attr_directory) {
                    auto [empty, eerr] = dir_is_empty(first);
                    if (eerr != FatStatus::Ok) raise(eerr);
                    if (!empty) raise(FatStatus::DirectoryNotEmpty);
                } else {
                    if (first == 1 || (first && first > cluster_limit()))
                        raise_fault(exception::FAT16::Fault::BadChain, first);
                }

                const FatStatus derr = mark_dirty();
                if (derr != FatStatus::Ok) raise(derr);

                txn.arm(current, index);

                u32 i = index;
                while (i > 0) {
                    --i;
                    auto [lfn, lerr] = dirptr(current, i);
                    if (lerr != FatStatus::Ok) raise(lerr);
                    const u8 head = static_cast<u8>(lfn->_8_3FN.name[0]);
                    if (head == 0xE5) break;
                    if (static_cast<u8>(lfn->_8_3FN.attribute) != 0x0F) break;
                    if (lfn->LFN.checksum != sfn_sum) break;

                    txn.remember_lfn(i, head);
                    auto [mut, merr] = dirptr_mut(current, i);
                    if (merr != FatStatus::Ok) {
                        const FatStatus rerr = txn.rollback();
                        if (rerr != FatStatus::Ok)
                            raise_fault(exception::FAT16::Fault::RollbackFailed);
                        raise(merr);
                    }
                    mut->_8_3FN.name[0] = 0xE5;
                }

                auto [mut, merr] = dirptr_mut(current, index);
                if (merr != FatStatus::Ok) {
                    const FatStatus rerr = txn.rollback();
                    if (rerr != FatStatus::Ok)
                        raise_fault(exception::FAT16::Fault::RollbackFailed);
                    raise(merr);
                }
                mut->_8_3FN.name[0] = 0xE5;

                if (first >= 2) {
                    const FatStatus ferr = free_chain(first);
                    if (ferr != FatStatus::Ok) {
                        const FatStatus rerr = txn.rollback();
                        if (rerr != FatStatus::Ok)
                            raise_fault(exception::FAT16::Fault::RollbackFailed);
                        raise(ferr);
                    }
                }

                // The directory entries and the chain are already removed in the
                // cache.  Commit the header rollback before flush: on I/O failure
                // the operation must not leave a visible file pointing at a freed
                // chain.
                txn.commit();

                const FatStatus serr = flush();
                if (serr != FatStatus::Ok) raise(serr);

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
        auto [entry, cluster, index, err] = resolv_dir(filename, dir_cluster, dir_index);
        if (err != FatStatus::Ok) raise(err);

        const u8 attr = static_cast<u8>(entry->_8_3FN.attribute);
        if (attr & 0x08) raise_fault(exception::FAT16::Fault::VolumeLabel);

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
        fi->dir_cluster = cluster;
        fi->dir_index = index;
        return reinterpret_cast<unsigned>(fi);
    }

    unsigned close(unsigned h) override {
        if (h) delete reinterpret_cast<FileInfo *>(h);
        const FatStatus err = flush();
        if (err != FatStatus::Ok) raise(err);
        return 0;
    }

    HotFunc unsigned read(void *buf, unsigned h, unsigned byte, unsigned count) override {
        auto *fi = reinterpret_cast<FileInfo *>(h);
        if (!fi) raise(FatStatus::InvalidHandle);
        if (fi->attr & Cluster::attr_directory) raise(FatStatus::IsDirectory);
        if (!buf && count) raise(FatStatus::InvalidHandle);

        const unsigned file_size = static_cast<unsigned>(fi->su_num);
        if (byte >= file_size || !count) return 0;
        if (count > file_size - byte) count = file_size - byte;

        const u16 head = static_cast<u16>(fi->su_start);
        if (head < 2) raise_fault(exception::FAT16::Fault::BadChain, head);

        auto file = chain(head);
        if (file.error() != FatStatus::Ok) raise(file.error());

        auto [got, err] = file.read(byte, buf, count);
        if (err != FatStatus::Ok) raise(err);
        return got;
    }

    HotFunc unsigned write(void *buf, unsigned h, unsigned byte, unsigned count) override {
        auto *fi = reinterpret_cast<FileInfo *>(h);
        if (!fi) raise(FatStatus::InvalidHandle);
        if (!count) return 0;
        if (!buf) raise(FatStatus::InvalidHandle);
        if (fi->attr & Cluster::attr_directory) raise(FatStatus::IsDirectory);
        if (fi->attr & Cluster::attr_read_only) raise(FatStatus::ReadOnly);

        const unsigned end = byte + count;
        if (end < byte) raise(FatStatus::FileTooLarge);

        const unsigned size = static_cast<unsigned>(fi->su_num);
        const u16 head = static_cast<u16>(fi->su_start);
        if (head == 1 || (head && head > cluster_limit()))
            raise_fault(exception::FAT16::Fault::BadChain, head);
        if (size && head < 2) raise_fault(exception::FAT16::Fault::BadChain, head);

        auto [old_dir, derr] = dirptr(fi->dir_cluster, fi->dir_index);
        if (derr != FatStatus::Ok) raise(derr);
        const DIR old_entry = *old_dir;

        FatStatus err = mark_dirty();
        if (err != FatStatus::Ok) raise(err);

        auto file = chain(head);
        if (file.error() != FatStatus::Ok) raise(file.error());

        class Txn {
            FATVolume &fs;
            FileInfo *fi;
            DIR old_entry;
            u16 old_head;
            u16 old_last;
            u16 first_new;
            bool committed = false;

            void rollback() {
                if (first_new) {
                    auto [entry, err] = fs.dirptr_mut(fi->dir_cluster, fi->dir_index);
                    if (err == FatStatus::Ok) *entry = old_entry;
                    if (old_last) fs.set_fat(old_last, Table<T>::EOC);
                    fs.free_chain(first_new);
                } else {
                    auto [entry, err] = fs.dirptr_mut(fi->dir_cluster, fi->dir_index);
                    if (err == FatStatus::Ok) *entry = old_entry;
                }
            }
        public:
            Txn(FATVolume &f, FileInfo *file_info, DIR old, u16 head_, u16 last_, u16 first_)
            : fs{f}, fi{file_info}, old_entry{old}, old_head{head_},
              old_last{last_}, first_new{first_} {}

            void commit() { committed = true; }
            ~Txn() { if (!committed) { try { rollback(); } catch (...) {} } }
        };

        u16 first_new = 0;
        u16 grow_old_last = 0;
        if (end > size) {
            auto [fn, ol, gerr] = file.ensure(end);
            if (gerr != FatStatus::Ok) raise(gerr);
            first_new = fn;
            grow_old_last = ol;
        }

        Txn txn{*this, fi, old_entry, head, grow_old_last, first_new};

        if (end > size && byte > size) {
            const FatStatus ferr = file.fill(size, 0, byte - size);
            if (ferr != FatStatus::Ok) raise(ferr);
        }

        auto [put, werr] = file.write(byte, buf, count);
        if (werr != FatStatus::Ok) raise(werr);

        auto [entry, eerr] = dirptr_mut(fi->dir_cluster, fi->dir_index);
        if (eerr != FatStatus::Ok) raise(eerr);

        entry->_8_3FN.attribute.archive = 1;
        entry->_8_3FN.first_cluster_low = file.first();
        entry->_8_3FN.first_cluster_high = 0;
        if (end > size) {
            fi->su_num = u64{end};
            fi->su_start = file.first();
            entry->_8_3FN.file_size = end;
        }

        if (put != count) raise(FatStatus::IoError);
        txn.commit();
        return put;
    }

    HotFunc Cluster::EntryList list(unsigned h) override {
        auto *fi = reinterpret_cast<FileInfo *>(h);
        if (!fi) raise(FatStatus::InvalidHandle);

        rtl::array<entry> scan;
        scan.append({fi->name, static_cast<size_t>(fi->su_num), fi->attr});

        if (fi->attr & Cluster::attr_directory) {
            const u16 first = static_cast<u16>(fi->su_start);
            typename Dir::Cursor cursor{this, first};
            if (cursor.error() != FatStatus::Ok) raise(cursor.error());
            LFN long_name;

            while (cursor) {
                auto [e, err] = *cursor;
                if (err != FatStatus::Ok) raise(err);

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
                if (!long_name.empty() &&
                    long_name.checksum() == _83Name{e}.checksum())
                    name = static_cast<String>(long_name);

                scan.append({
                    rtl::move(name),
                    (raw_attr & 0x10) ? 0u : e->_8_3FN.file_size,
                    static_cast<u32>(raw_attr)
                });

                long_name.reset();
                ++cursor;
            }

            if (cursor.error() != FatStatus::Ok) raise(cursor.error());
        }

        Cluster::EntryList out{scan.size()};
        for (auto &e : scan) out.append(rtl::move(e));
        return out;
    }

    unsigned control(unsigned cmd_id, String param, void *, unsigned) override {
        if (cmd_id == 0) set_filesystem_name(param.c_str());
        return 0;
    }

    void status() override {}

    void *mmap(unsigned h, void *nice_address) override {
        auto *fip = reinterpret_cast<FileInfo *>(h);
        if (!fip) raise(FatStatus::InvalidHandle);
        if (nice_address) { /* ignored */ }

        const size_t file_size = static_cast<size_t>(fip->su_num);
        auto *buf = new u8[file_size];
        const unsigned got = read(buf, h, 0, static_cast<unsigned>(file_size));
        if (got != file_size) {
            delete[] buf;
            raise(FatStatus::IoError);
        }
        return buf;
    }

private:
    FatStatus mark_dirty() {
        if (m_dirty) return FatStatus::Ok;

        auto [value, err] = Base::get_reserved(1);
        if (err != FatStatus::Ok) return err;
        if (!(value & Table<T>::CLEAN)) return FatStatus::Ok;

        value &= static_cast<u16>(~Table<T>::CLEAN);
        err = Base::set_reserved(1, value);
        if (err != FatStatus::Ok) return err;
        err = Base::flush();
        if (err != FatStatus::Ok) return err;

        m_dirty = true;
        return FatStatus::Ok;
    }

    static bool alias_char(char c) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9'))
            return true;
        switch (c) {
        case '$': case '%': case '\'': case '-': case '_': case '@':
        case '~': case '`': case '!': case '(': case ')': case '{':
        case '}': case '^': case '#': case '&':
            return true;
        default:
            return false;
        }
    }

    static char alias_upper(char c) {
        if (c >= 'a' && c <= 'z') return static_cast<char>(c - 'a' + 'A');
        return c;
    }

    static bool valid_lfn_name(const String &name) {
        const unsigned n = name.length();
        if (!n || n > 255) return false;
        if (n == 1 && name.c_str()[0] == '.') return false;
        if (n == 2 && name.c_str()[0] == '.' && name.c_str()[1] == '.') return false;

        const char *s = name.c_str();
        for (unsigned i = 0; i < n; ++i) {
            const char c = s[i];
            if (static_cast<u8>(c) < 0x20) return false;
            switch (c) {
            case '\\': case '/': case ':': case '*': case '"':
            case '<': case '>': case '|':
                return false;
            default:
                break;
            }
        }
        return true;
    }

    rtl::pair<_83Name, FatStatus> make_alias(u16 parent, const String &name) {
        const char *s = name.c_str();
        const unsigned n = name.length();

        unsigned dot = n;
        for (unsigned i = 0; i < n; ++i)
            if (s[i] == '.') dot = i;

        const unsigned base_len = (dot == n) ? n : dot;
        const unsigned ext_len = (dot == n) ? 0 : n - dot - 1;

        char base[6];
        unsigned bl = 0;
        for (unsigned i = 0; i < base_len && bl < sizeof base; ++i) {
            const char c = s[i];
            if (alias_char(c)) base[bl++] = alias_upper(c);
        }
        if (!bl) {
            base[0] = 'F'; base[1] = 'I'; base[2] = 'L'; base[3] = 'E';
            bl = 4;
        }

        char ext[3];
        unsigned el = 0;
        for (unsigned i = 0; i < ext_len && el < sizeof ext; ++i) {
            const char c = s[dot + 1 + i];
            if (alias_char(c)) ext[el++] = alias_upper(c);
        }

        for (unsigned num = 1; num < 1000000; ++num) {
            char digits[8];
            unsigned dn = 0;
            unsigned v = num;
            while (v && dn < sizeof digits) {
                digits[dn++] = static_cast<char>('0' + v % 10);
                v /= 10;
            }
            for (unsigned i = 0; i < dn / 2; ++i) {
                const char t = digits[i];
                digits[i] = digits[dn - 1 - i];
                digits[dn - 1 - i] = t;
            }

            const unsigned keep = (8 - 1 - dn < bl) ? 8 - 1 - dn : bl;
            if (!keep) continue;

            char alias[20];
            unsigned at = 0;
            for (unsigned i = 0; i < keep; ++i) alias[at++] = base[i];
            alias[at++] = '~';
            for (unsigned i = 0; i < dn; ++i) alias[at++] = digits[i];
            if (el) {
                alias[at++] = '.';
                for (unsigned i = 0; i < el; ++i) alias[at++] = ext[i];
            }
            alias[at] = '\0';

            String alias_string{alias};
            _83Name candidate{alias_string};
            if (!candidate.valid()) continue;

            auto [entry, index, err] = find_dir_entry(parent, alias_string);
            if (err == FatStatus::NotFound) return {candidate, FatStatus::Ok};
            if (err != FatStatus::Ok) return {candidate, err};
        }
        return {_83Name{}, FatStatus::NoSpace};
    }

    FatStatus write_lfn(u16 parent, u32 slot, const String &name,
                        const _83Name &sfn, unsigned count) {
        const char *s = name.c_str();
        const unsigned n = name.length();
        const u8 sum = sfn.checksum();

        for (unsigned order = count; order >= 1; --order) {
            auto [entry, err] = dirptr_mut(parent, slot + (count - order));
            if (err != FatStatus::Ok) return err;

            u8 *raw = reinterpret_cast<u8 *>(entry);
            for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;

            raw[0] = static_cast<u8>(order | (order == count ? 0x40 : 0));
            raw[11] = 0x0F;
            raw[12] = 0;
            raw[13] = sum;

            u16 codes[13];
            for (unsigned k = 0; k < 13; ++k) {
                const unsigned pos = (order - 1) * 13 + k;
                if (pos < n) {
                    const u8 c = static_cast<u8>(s[pos]);
                    codes[k] = c < 0x80 ? static_cast<u16>(c)
                                        : static_cast<u16>('?');
                } else if (pos == n) {
                    codes[k] = 0;
                } else {
                    codes[k] = 0xFFFF;
                }
            }

            for (unsigned i = 0; i < 5; ++i) entry->LFN.first_name[i] = codes[i];
            for (unsigned i = 0; i < 6; ++i) entry->LFN.next_name[i] = codes[5 + i];
            for (unsigned i = 0; i < 2; ++i) entry->LFN.final_name[i] = codes[11 + i];
        }
        return FatStatus::Ok;
    }

    rtl::pair<CreatedEntry, FatStatus> new_entry(
        u16 parent, const String &name, u32 attr)
    {
        const _83Name direct{name};
        const bool need_lfn = !direct.valid();

        _83Name fname = direct;
        unsigned lfn_count = 0;
        if (need_lfn) {
            if (!valid_lfn_name(name)) return {CreatedEntry{}, FatStatus::InvalidName};
            lfn_count = (name.length() + 12) / 13;
            if (!lfn_count || lfn_count > 20)
                return {CreatedEntry{}, FatStatus::NameTooLong};
            auto [alias, aerr] = make_alias(parent, name);
            if (aerr != FatStatus::Ok) return {CreatedEntry{}, aerr};
            fname = alias;
        }
        if (attr & ~0x3Fu) return {CreatedEntry{}, FatStatus::InvalidAttribute};
        if (attr & 0x08) return {CreatedEntry{}, FatStatus::InvalidAttribute};

        auto [exist, eidx, eerr] = find_dir_entry(parent, name);
        if (eerr == FatStatus::Ok) return {CreatedEntry{}, FatStatus::Exists};
        if (eerr != FatStatus::NotFound) return {CreatedEntry{}, eerr};

        auto [slot, tail, ferr] = find_free_run(parent, lfn_count + 1);
        if (ferr != FatStatus::Ok) return {CreatedEntry{}, ferr};

        const FatStatus derr = mark_dirty();
        if (derr != FatStatus::Ok) return {CreatedEntry{}, derr};

        CreatedEntry made;
        made.parent = parent;
        made.slot = slot;
        made.lfn_count = static_cast<u8>(lfn_count);
        made.tail = tail;

        for (unsigned i = 0; i <= lfn_count; ++i) {
            auto [entry, err] = dirptr(parent, slot + i);
            if (err != FatStatus::Ok) return {CreatedEntry{}, err};
            made.old_heads[i] = static_cast<u8>(entry->_8_3FN.name[0]);
        }
        if (tail) {
            auto [entry, err] = dirptr(parent, slot + lfn_count + 1);
            if (err != FatStatus::Ok) return {CreatedEntry{}, err};
            made.tail_old = static_cast<u8>(entry->_8_3FN.name[0]);
        }

        class Txn {
            FATVolume &fs;
            CreatedEntry &made;
            bool committed = false;
        public:
            Txn(FATVolume &f, CreatedEntry &m) : fs{f}, made{m} {}
            void commit() { committed = true; }
            ~Txn() { if (!committed) { try { fs.restore_created(made, true); } catch (...) {} } }
        } txn{*this, made};

        if (attr & attr_directory) {
            auto [cluster, cerr] = alloc_cluster();
            if (cerr != FatStatus::Ok) return {CreatedEntry{}, cerr};
            made.cluster = cluster;

            auto dir = chain(cluster);
            if (dir.error() != FatStatus::Ok) return {CreatedEntry{}, dir.error()};
            if (!dir.size())
                raise_fault(exception::FAT16::Fault::InconsistentState, cluster);
            if (dir.fill(0, 0, dir.size()) != FatStatus::Ok)
                return {CreatedEntry{}, FatStatus::IoError};

            auto [dot, doterr] = dirptr_mut(cluster, 0);
            if (doterr != FatStatus::Ok) return {CreatedEntry{}, doterr};
            u8 *dot_raw = reinterpret_cast<u8 *>(dot);
            for (unsigned i = 0; i < sizeof(DIR); ++i) dot_raw[i] = 0;
            for (unsigned i = 0; i < 8; ++i) dot->_8_3FN.name[i] = ' ';
            for (unsigned i = 0; i < 3; ++i) dot->_8_3FN.ext[i] = ' ';
            dot->_8_3FN.name[0] = '.';
            dot->_8_3FN.attribute.dir = 1;
            dot->_8_3FN.Creation_time_in_hour_minute_second = fat_default_time;
            dot->_8_3FN.Creation_Date = fat_default_date;
            dot->_8_3FN.Last_access_Date = fat_default_date;
            dot->_8_3FN.Last_modification_time = fat_default_time;
            dot->_8_3FN.Last_modification_date = fat_default_date;
            dot->_8_3FN.first_cluster_low = cluster;

            auto [dotdot, dderr] = dirptr_mut(cluster, 1);
            if (dderr != FatStatus::Ok) return {CreatedEntry{}, dderr};
            u8 *dotdot_raw = reinterpret_cast<u8 *>(dotdot);
            for (unsigned i = 0; i < sizeof(DIR); ++i) dotdot_raw[i] = 0;
            for (unsigned i = 0; i < 8; ++i) dotdot->_8_3FN.name[i] = ' ';
            for (unsigned i = 0; i < 3; ++i) dotdot->_8_3FN.ext[i] = ' ';
            dotdot->_8_3FN.name[0] = '.';
            dotdot->_8_3FN.name[1] = '.';
            dotdot->_8_3FN.attribute.dir = 1;
            dotdot->_8_3FN.Creation_time_in_hour_minute_second = fat_default_time;
            dotdot->_8_3FN.Creation_Date = fat_default_date;
            dotdot->_8_3FN.Last_access_Date = fat_default_date;
            dotdot->_8_3FN.Last_modification_time = fat_default_time;
            dotdot->_8_3FN.Last_modification_date = fat_default_date;
            dotdot->_8_3FN.first_cluster_low = (parent >= 2) ? parent : 0;
        }

        if (need_lfn) {
            const FatStatus lerr = write_lfn(parent, slot, name, fname, lfn_count);
            if (lerr != FatStatus::Ok) return {CreatedEntry{}, lerr};
        }

        const u32 entry_slot = slot + lfn_count;
        auto [entry, werr] = dirptr_mut(parent, entry_slot);
        if (werr != FatStatus::Ok) return {CreatedEntry{}, werr};

        u8 *raw = reinterpret_cast<u8 *>(entry);
        for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;

        for (unsigned i = 0; i < 8; ++i) entry->_8_3FN.name[i] = fname.raw()[i];
        for (unsigned i = 0; i < 3; ++i) entry->_8_3FN.ext[i] = fname.raw()[8 + i];
        const u8 attr_byte = static_cast<u8>(attr) |
            ((attr & attr_directory) ? 0x00 : 0x20);
        *reinterpret_cast<u8 *>(&entry->_8_3FN.attribute) = attr_byte;
        entry->_8_3FN.re_ = fname.nt_flags();
        entry->_8_3FN.Creation_time_in_hour_minute_second = fat_default_time;
        entry->_8_3FN.Creation_Date = fat_default_date;
        entry->_8_3FN.Last_access_Date = fat_default_date;
        entry->_8_3FN.Last_modification_time = fat_default_time;
        entry->_8_3FN.Last_modification_date = fat_default_date;
        entry->_8_3FN.first_cluster_low = made.cluster;
        entry->_8_3FN.first_cluster_high = 0;
        entry->_8_3FN.file_size = 0;

        if (tail) {
            auto [next, nerr] = dirptr_mut(parent, slot + lfn_count + 1);
            if (nerr != FatStatus::Ok) return {CreatedEntry{}, nerr};
            next->_8_3FN.name[0] = 0;
        }

        const FatStatus flush_err = flush();
        if (flush_err != FatStatus::Ok) return {CreatedEntry{}, flush_err};
        txn.commit();
        return {made, FatStatus::Ok};
    }

    void set_filesystem_name(char *) {}
};

}
