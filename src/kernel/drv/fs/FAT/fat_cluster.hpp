#pragma once

#include <global/type.hpp>
#include <global/macro.hpp>
#include <HL/utility>
#include "cache.hpp"
#include "fat_struc.hpp"
#include "fat_error.hpp"

namespace {

template<typename T>
class ClusterView : public SectorCache<T> {
    using SectorCache<T>::sector;
    using SectorCache<T>::invalidate;
    using SectorCache<T>::set_max_cache;
    using SectorCache<T>::set_sector_size;
    using SectorCache<T>::sector_bytes;

public:
    FatStatus flush() { return SectorCache<T>::flush(); }

protected:
    size_t sector_size() const { return SectorCache<T>::sector_bytes(); }

private:
    rtl::pair<u16, FatStatus> cluster_at(u16 cluster_start, size_t offset) {
        if (cluster_start == 0) {
            const size_t per = cluster_size(0) * sector_size();
            if (!per)
                throw exception::FAT16{exception::FAT16::Fault::InconsistentState, 0};
            if (offset < per) return {0, FatStatus::Ok};
            throw exception::FAT16{exception::FAT16::Fault::BadIndex};
        }
        if (cluster_start < 2 || cluster_start > cluster_limit())
            throw exception::FAT16{exception::FAT16::Fault::BadCluster, cluster_start};

        u16 clu = cluster_start;
        u32 hops = 0;
        const u16 limit = cluster_limit();

        while (clu >= 2 && clu <= limit) {
            const size_t per = cluster_size(clu) * sector_size();
            if (!per)
                throw exception::FAT16{exception::FAT16::Fault::InconsistentState, clu};
            if (offset < per) return {clu, FatStatus::Ok};
            offset -= per;

            auto [next, err] = get_fat(clu);
            if (err != FatStatus::Ok) return {0, err};
            if (next >= eoc() || next < 2 || next > limit)
                throw exception::FAT16{exception::FAT16::Fault::BadChain, clu};
            clu = next;
            if (++hops > limit)
                throw exception::FAT16{exception::FAT16::Fault::BadChain, clu};
        }

        throw exception::FAT16{exception::FAT16::Fault::BadIndex};
    }

    rtl::pair<u8 *, FatStatus> ptr_of(u16 cluster, size_t offset, bool dirty) {
        auto [c, cerr] = cluster_at(cluster, offset);
        if (cerr != FatStatus::Ok) return {nullptr, cerr};

        const size_t per = cluster_size(c) * sector_size();
        if (!per)
            throw exception::FAT16{exception::FAT16::Fault::InconsistentState, c};

        const size_t off = offset % per;
        auto [p, serr] = sector(cluster_to_sector(c) + off / sector_size(), dirty);
        if (serr != FatStatus::Ok) return {nullptr, serr};

        return {p + off % sector_size(), FatStatus::Ok};
    }

    inline size_t cluster_size(u16 c) { return static_cast<T *>(this)->cluster_size(c); }
    inline u32 cluster_to_sector(u16 c) { return static_cast<T *>(this)->cluster_to_sector(c); }
    inline u16 cluster_limit() { return static_cast<T *>(this)->cluster_limit(); }
    inline u16 eoc() { return static_cast<T *>(this)->eoc(); }
    inline rtl::pair<u16, FatStatus> get_fat(u16 cluster) { return static_cast<T *>(this)->get_fat(cluster); }
    inline rtl::tuple<u16, u16, FatStatus> grow(u16 &head, unsigned need) {
        return static_cast<T *>(this)->grow(head, need);
    }

protected:
    ClusterView() : SectorCache<T>{} {}

    void init(size_t cache_size, unsigned bytes_per_sector) {
        set_sector_size(bytes_per_sector);
        set_max_cache(cache_size);
    }
    rtl::pair<u8 *, FatStatus> ptr(u16 cluster, size_t offset) { return ptr_of(cluster, offset, false); }
    rtl::pair<u8 *, FatStatus> ptr_mut(u16 cluster, size_t offset) { return ptr_of(cluster, offset, true); }
    rtl::pair<u8, FatStatus> get(u16 cluster, size_t offset) {
        auto [p, err] = ptr(cluster, offset);
        if (err != FatStatus::Ok) return {0, err};
        return {*p, FatStatus::Ok};
    }
    FatStatus set(u16 cluster, size_t offset, u8 v) {
        auto [p, err] = ptr_mut(cluster, offset);
        if (err != FatStatus::Ok) return err;
        *p = v;
        return FatStatus::Ok;
    }
    rtl::pair<DIR *, FatStatus> dirptr(u16 cluster, size_t offset) {
        auto [p, err] = ptr(cluster, offset * sizeof(DIR));
        return {reinterpret_cast<DIR *>(p), err};
    }
    rtl::pair<DIR *, FatStatus> dirptr_mut(u16 cluster, size_t offset) {
        auto [p, err] = ptr_mut(cluster, offset * sizeof(DIR));
        return {reinterpret_cast<DIR *>(p), err};
    }
public:
    class Chain {
        ClusterView *view;
        u16 head;
        u16 tail = 0;
        u32 len = 0;
        FatStatus m_error = FatStatus::Ok;

        FatStatus measure() {
            u32 bytes = 0;
            u16 c = head;
            u32 hops = 0;

            if (head == 0) {
                len = 0;
                return FatStatus::Ok;
            }
            if (head == 1)
                throw exception::FAT16{exception::FAT16::Fault::BadChain, head};

            while (c >= 2) {
                if (c > view->cluster_limit())
                    throw exception::FAT16{exception::FAT16::Fault::BadCluster, c};
                const size_t per = view->cluster_size(c) * view->sector_size();
                if (!per)
                    throw exception::FAT16{exception::FAT16::Fault::InconsistentState, c};
                bytes += static_cast<u32>(per);

                tail = c;
                auto [next, err] = view->get_fat(c);
                if (err != FatStatus::Ok) return err;
                if (next >= view->eoc()) break;
                if (next < 2 || next > view->cluster_limit())
                    throw exception::FAT16{exception::FAT16::Fault::BadChain, c};
                c = next;
                if (++hops > view->cluster_limit())
                    throw exception::FAT16{exception::FAT16::Fault::BadChain, c};
            }

            len = bytes;
            return FatStatus::Ok;
        }

    public:
        Chain(ClusterView *v, u16 h): view{v}, head{h} {
            m_error = measure();
        }

        u32 size() const { return len; }
        u16 first() const { return head; }
        u16 last() const { return tail; }
        FatStatus error() const { return m_error; }

        rtl::pair<unsigned, FatStatus> read(u32 offset, void *buf, u32 count) {
            if (m_error != FatStatus::Ok) return {0, m_error};
            if (!buf && count) return {0, FatStatus::InvalidHandle};

            u8 *dst = static_cast<u8 *>(buf);
            for (u32 i = 0; i < count; ++i) {
                auto [p, err] = view->ptr(head, offset + i);
                if (err != FatStatus::Ok) {
                    m_error = err;
                    return {i, err};
                }
                dst[i] = *p;
            }
            return {count, FatStatus::Ok};
        }

        rtl::pair<unsigned, FatStatus> write(u32 offset, const void *buf, u32 count) {
            if (m_error != FatStatus::Ok) return {0, m_error};
            if (!buf && count) return {0, FatStatus::InvalidHandle};

            const u8 *src = static_cast<const u8 *>(buf);
            for (u32 i = 0; i < count; ++i) {
                auto [p, err] = view->ptr_mut(head, offset + i);
                if (err != FatStatus::Ok) {
                    m_error = err;
                    return {i, err};
                }
                *p = src[i];
            }
            return {count, FatStatus::Ok};
        }

        FatStatus fill(u32 offset, u8 value, u32 count) {
            if (m_error != FatStatus::Ok) return m_error;

            for (u32 i = 0; i < count; ++i) {
                auto [p, err] = view->ptr_mut(head, offset + i);
                if (err != FatStatus::Ok) {
                    m_error = err;
                    return err;
                }
                *p = value;
            }
            return FatStatus::Ok;
        }

        rtl::tuple<u16, u16, FatStatus> ensure(u32 bytes) {
            const u32 per = static_cast<u32>(view->cluster_size(2) * view->sector_size());
            if (!per)
                throw exception::FAT16{exception::FAT16::Fault::InconsistentState, 2};
            const u32 need = (bytes + per - 1) / per;

            auto [first_new, old_last, err] = view->grow(head, need);
            if (err != FatStatus::Ok) {
                m_error = err;
                return {first_new, old_last, err};
            }
            if (bytes > len) len = bytes;
            return {first_new, old_last, FatStatus::Ok};
        }
    };

    Chain chain(u16 head) { return Chain(this, head); }
};

}
