#pragma once

#include <global/type.hpp>
#include <global/macro.hpp>
#include <HL/utility>
#include "cache.hpp"
#include "fat_struc.hpp"

namespace {

template<typename T>
class ClusterView : public SectorCache<T> {
    using SectorCache<T>::sector;
    using SectorCache<T>::invalidate;
    using SectorCache<T>::set_max_cache;
    using SectorCache<T>::set_sector_size;
    using SectorCache<T>::sector_bytes;

protected:
    size_t sector_size() const { return SectorCache<T>::sector_bytes(); }

private:
    u16 cluster_at(u16 cluster_start, size_t offset) {
        if (cluster_start == 1) return 1;

        u16 clu = cluster_start;
        u32 hops = 0;
        const u16 limit = cluster_limit();

        while (clu == 0 || (clu >= 2 && clu <= limit)) {
            const size_t per = cluster_size(clu) * sector_size();
            if (!per) return 1;
            if (offset < per) return clu;
            offset -= per;

            auto [next, err] = get_fat(clu);
            if (err || next >= eoc() || next < 2 || next > limit) return 1;
            clu = next;
            if (++hops > limit) return 1;
        }
        return 1;
    }

    rtl::pair<u8 *, bool> ptr_of(u16 cluster, size_t offset, bool dirty) {
        const u16 c = cluster_at(cluster, offset);
        if (c == 1) return {nullptr, true};

        const size_t per = cluster_size(c) * sector_size();
        if (!per) return {nullptr, true};

        const size_t off = offset % per;
        u8 *p = sector(cluster_to_sector(c) + off / sector_size(), dirty);
        if (!p) return {nullptr, true};

        return {p + off % sector_size(), false};
    }

    inline size_t cluster_size(u16 c) { return static_cast<T *>(this)->cluster_size(c); }
    inline u32 cluster_to_sector(u16 c) { return static_cast<T *>(this)->cluster_to_sector(c); }
    inline u16 cluster_limit() { return static_cast<T *>(this)->cluster_limit(); }
    inline u16 eoc() { return static_cast<T *>(this)->eoc(); }
    inline rtl::pair<u16, bool> get_fat(u16 cluster) { return static_cast<T *>(this)->get_fat(cluster); }
    inline bool grow(u16 &head, unsigned need) { return static_cast<T *>(this)->grow(head, need); }

protected:
    ClusterView() : SectorCache<T>{} {}

    void init(size_t cache_size, unsigned bytes_per_sector) {
        set_sector_size(bytes_per_sector);
        set_max_cache(cache_size);
    }
    rtl::pair<u8 *, bool>ptr(u16 cluster, size_t offset) { return ptr_of(cluster, offset, false); }
    rtl::pair<u8 *, bool>ptr_mut(u16 cluster, size_t offset) { return ptr_of(cluster, offset, true); }
    rtl::pair<u8, bool> get(u16 cluster, size_t offset) {
        auto [p, err] = ptr(cluster, offset);
        if (err) return {0, true};
        return {*p, false};
    }
    bool set(u16 cluster, size_t offset, u8 v) {
        auto [p, err] = ptr_mut(cluster, offset);
        if (err) return true;
        *p = v;
        return false;
    }
    rtl::pair<DIR *, bool> dirptr(u16 cluster, size_t offset) {
        auto [p,e] = ptr(cluster, offset * sizeof(DIR));
        return {(DIR *)p, e};
    }
    rtl::pair<DIR *, bool> dirptr_mut(u16 cluster, size_t offset) {
        auto [p,e] = ptr_mut(cluster, offset * sizeof(DIR));
        return {(DIR *)p, e};
    }
public:
    class Chain {
        ClusterView *view;
        u16 head;
        u32 len;
        mutable bool m_bad = false;

        u32 measure() {
            u32 bytes = 0;
            u16 c = head;
            u32 hops = 0;

            while (c >= 2) {
                if (c > view->cluster_limit()) { m_bad = true; break; }
                const size_t per = view->cluster_size(c) * view->sector_size();
                if (!per) { m_bad = true; break; }
                bytes += static_cast<u32>(per);

                auto [next, err] = view->get_fat(c);
                if (err) { m_bad = true; break; }
                if (next >= view->eoc()) break;
                if (next < 2 || next > view->cluster_limit()) { m_bad = true; break; }
                c = next;
                if (++hops > view->cluster_limit()) { m_bad = true; break; }
            }

            return bytes;
        }

    public:
        Chain(ClusterView *v, u16 h): view{v}, head{h}, len{0} {
            len = measure();
        }

        u32 size() const { return len; }
        u16 first() const { return head; }
        bool bad() const { return m_bad; }

        HotFunc u8 operator [] (u32 offset) const {
            auto [p, err] = view->ptr(head, offset);
            if (err) { m_bad = true; return 0; }
            return *p;
        }

        HotFunc u8 &operator [] (u32 offset) {
            static u8 dummy = 0;

            auto [p, err] = view->ptr_mut(head, offset);
            if (err) { m_bad = true; return dummy; }
            return *p;
        }

        bool ensure(u32 bytes) {
            const u32 per = static_cast<u32>(view->cluster_size(2) * view->sector_size());
            if (!per) { m_bad = true; return false; }
            const u32 need = (bytes + per - 1) / per;

            if (!view->grow(head, need)) { m_bad = true; return false; }
            if (bytes > len) len = bytes;
            return true;
        }
    };

    Chain chain(u16 head) { return Chain(this, head); }
};

}
