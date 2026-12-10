#pragma once

#include <global/type.hpp>
#include <HL/list>
#include <HL/utility>
#include "fat_error.hpp"

namespace {

struct CacheObj {
    u32 sector;
    u8 data[4096];
    bool dirty;
};

template<typename T>
class SectorCache {
    rtl::list<CacheObj> m_cache;
    size_t m_max = 8;
    unsigned m_sector_size = 512;

    CacheObj* find(u32 sector) {
        for (auto& e : m_cache) if (e.sector == sector) return &e;
        return nullptr;
    }
    rtl::pair<CacheObj*, FatStatus> load(u32 sector) {
        if (m_cache.get_size() >= m_max) {
            CacheObj &it = *m_cache.begin();
            if (it.dirty && disk_write(it.data, it.sector, 1) == (unsigned)-1)
                return {nullptr, FatStatus::IoError};
            m_cache.remove(&it);
        }
        CacheObj *e = m_cache.space_append();
        new (e) CacheObj{sector, {}, false};
        if (disk_read(&e->data, sector, 1) == (unsigned)-1) {
            m_cache.remove(e);
            return {nullptr, FatStatus::IoError};
        }
        return {e, FatStatus::Ok};
    }
    inline unsigned disk_read(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_read(b, s, c); }
    inline unsigned disk_write(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_write(b, s, c); }
protected:
    SectorCache() = default;
    ~SectorCache() {
        for (auto &e : m_cache)
            if (e.dirty) disk_write(e.data, e.sector, 1);
    }

    rtl::pair<u8*, FatStatus> sector(u32 sector, bool dirty = false) {
        CacheObj* e = find(sector);
        if (!e) {
            auto [loaded, err] = load(sector);
            if (err != FatStatus::Ok) return {nullptr, err};
            e = loaded;
        }
        if (dirty) e->dirty = true;
        return {e->data, FatStatus::Ok};
    }

    FatStatus flush() {
        for (auto &e : m_cache) {
            if (e.dirty && disk_write(e.data, e.sector, 1) == (unsigned)-1)
                return FatStatus::IoError;
            e.dirty = false;
        }
        return FatStatus::Ok;
    }

    FatStatus invalidate(u32 sector) {
        for (auto &it : m_cache) {
            if (it.sector == sector) {
                if (it.dirty && disk_write(it.data, it.sector, 1) == (unsigned)-1)
                    return FatStatus::IoError;
                m_cache.remove(&it);
                return FatStatus::Ok;
            }
        }
        return FatStatus::Ok;
    }
    size_t dirty_sectors() {
        size_t n = 0;
        for (auto &e : m_cache) if (e.dirty) ++n;
        return n;
    }
    void set_max_cache(size_t max) { m_max = max; }
    void set_sector_size(unsigned bytes) {
        if (bytes == 512 || bytes == 1024 || bytes == 2048 || bytes == 4096)
            m_sector_size = bytes;
    }
    size_t sector_bytes() const { return m_sector_size; }
};

template<typename T>
class SectorView : public SectorCache<T> {
    using SectorCache<T>::sector;
    using SectorCache<T>::invalidate;
    using SectorCache<T>::set_max_cache;
    using SectorCache<T>::set_sector_size;
    using SectorCache<T>::sector_bytes;

    size_t sector_start = 0;
    size_t sector_count = 0;

    u32 sector_at(size_t offset) {
        return static_cast<u32>(offset / sector_bytes() + sector_start);
    }
    rtl::pair<u8 *, FatStatus> ptr_of(size_t offset, bool dirty) {
        auto sec = sector_at(offset);
        if (sec >= sector_start + sector_count)
            throw exception::FAT16{exception::FAT16::Fault::BadIndex};

        auto [p, err] = sector(sec, dirty);
        if (err != FatStatus::Ok) return {nullptr, err};

        return {p + offset % sector_bytes(), FatStatus::Ok};
    }
public:
    FatStatus flush() { return SectorCache<T>::flush(); }
protected:
    rtl::pair<u8 *, FatStatus> ptr(size_t offset) { return ptr_of(offset, false); }
    rtl::pair<u8 *, FatStatus> ptr_mut(size_t offset) { return ptr_of(offset, true); }
protected:
    SectorView(): SectorCache<T>{} {}

    void init(size_t start, size_t count, unsigned bytes_per_sector, size_t max_cache = 4) {
        sector_start = start;
        sector_count = count;
        set_sector_size(bytes_per_sector);
        set_max_cache(max_cache);
    }
    rtl::pair<u8, FatStatus> get(size_t offset) {
        auto [p, error] = ptr(offset);
        if (error != FatStatus::Ok) return {0, error};
        return {*p, FatStatus::Ok};
    }
    FatStatus set(size_t offset, u8 v) {
        auto [p, error] = ptr_mut(offset);
        if (error != FatStatus::Ok) return error;
        *p = v;
        return FatStatus::Ok;
    }
};

}
