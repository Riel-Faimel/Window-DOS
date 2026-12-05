#include "fat_struc.hpp"
#include "cache.hpp"
#undef LocalDebug
#include <global/macro.hpp>
#include <global/new.hpp>
#include <interface/hardev/drvhead.hpp>
#include <interface/knlobj/knlobj.hpp>
#include <interface/knlobj/converter.hpp>
#include <string>
#include <utility>
#include <stdio>
#include <SrvDevMgr/dls.hpp>

namespace {
    
u8 calc_checksum(char *name) {
    u8 sum = 0;
    for (int i = 0; i < 11; i++) {
        sum = ((sum & 1) ? 0x80 : 0) + (sum >> 1) + name[i];
    }
    return sum;
}

inline bool name_equal(const String &a, const String &b) {
    if (a.length() != b.length()) return false;

    const char *pa = a.c_str();
    const char *pb = b.c_str();
    for (unsigned i = 0; i < a.length(); ++i) {
        char ca = pa[i];
        char cb = pb[i];
        if (ca >= 'a' && ca <= 'z') ca = static_cast<char>(ca - 'a' + 'A');
        if (cb >= 'a' && cb <= 'z') cb = static_cast<char>(cb - 'a' + 'A');
        if (ca != cb) return false;
    }
    return true;
}

String short_name(const DIR *e) {
    String name;
    for (auto ch : e->_8_3FN.name) {
        if (ch == ' ') break;
        name += ch;
    }
    if (e->_8_3FN.ext[0] != ' ') {
        name += '.';
        for (auto ch : e->_8_3FN.ext) {
            if (ch == ' ') break;
            name += ch;
        }
    }
    return name;
}

u8 kind_of(const DIR *e) {
    return e->_8_3FN.attribute.dir
        ? static_cast<u8>(Cluster::FileKind::directory)
        : static_cast<u8>(Cluster::FileKind::file);
}

bool make_83(const String &name, char out[11]) {
    for (unsigned i = 0; i < 11; ++i) out[i] = ' ';

    const char *s = name.c_str();
    const unsigned n = name.length();

    unsigned dot = n;
    for (unsigned i = 0; i < n; ++i) if (s[i] == '.') dot = i;

    unsigned k = 0;
    for (unsigned i = 0; i < dot && k < 8; ++i) {
        char c = s[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (c == ' ' || c == '.' || c == '\\' || c == ':' || c == '*' || c == '?') return false;
        out[k++] = c;
    }

    if (dot < n) {
        k = 8;
        for (unsigned i = dot + 1; i < n && k < 11; ++i) {
            char c = s[i];
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            if (c == ' ' || c == '.' || c == '\\' || c == ':' || c == '*' || c == '?') return false;
            out[k++] = c;
        }
    }

    return out[0] != ' ';
}

} // namespace 

template<typename T>
class FATTable : public SectorView<FATTable<T>> {
    using SectorView<FATTable<T>>::get;
    using SectorView<FATTable<T>>::set;
    LocalDebugInfo(
        using SectorView<FATTable<T>>::ptr;
    )
    size_t sector_count;
    
protected:
    FATTable(): SectorView<FATTable<T>>{} {}
    ~FATTable(){
        for (u16 i = 0; i < sector_count * 512 / 2; i++) {
            set_fat(i, 0);
        }
    }
    void init(u16 start, u16 max_cluster, size_t max_cache = 4) {
        SectorView<FATTable<T>>::init(start, max_cluster, max_cache);
        LocalDebugInfo(
            auto [p, err] = ptr(0);
            if (err) kout << "[Fault] ptr err\n";
            for (auto i : rtl::range{512}) {
                print_hex(p[i], false);print_char(' ');
            }
            while (1);
        )
    }
    
    rtl::pair<u16, bool> get_fat(u16 cluster) {
        if (cluster == 0) return {0, true};
        auto [high, err1] = get(cluster * 2u + 1u);
        auto [low, err2] = get(cluster * 2u); // cluster as offset in FAT
        LocalDebugInfo(
            if (err1 || err2) kout << "[Fault] ptr error\n";
            kout << u16{(high << 8) | low};
            while(1);
        )
        if (err1 || err2) return {0, true};
        return {static_cast<u16>((high << 8) | low), false};
    }
    bool set_fat(u16 cluster, u16 value) {
        u8 low = static_cast<u8>(value & 0xFF);
        u8 high = static_cast<u8>((value >> 8) & 0xFF);
        auto err1 = set(cluster * 2, low);
        auto err2 = set(cluster * 2 + 1, high);
        return !err1 && !err2;
    }
    rtl::pair<u16, bool> alloc_cluster() {
        for (u16 offset = 4; ; offset += 2) {
            auto [low, errl] = get(offset);
            auto [high, errh] = get(offset + 1);
            if (errl || errh) return {0, true};
            if (!high && !low) {
                set(offset, 0xFF);
                set(offset + 1, 0xFF);
                return {static_cast<u16>(offset / 2), false};
            }
        }
    }
    void free_chain(u16 cluster) {
        while (cluster >= 2) {
            auto [next, err] = get_fat(cluster);
            set_fat(cluster, 0);
            if (err) break;
            cluster = next;
        }
    }

    bool grow(u16 &head, unsigned need) {
        u16 last = 0;
        unsigned have = 0;

        if (head >= 2) {
            last = head;
            have = 1;

            for (;;) {
                auto [next, err] = get_fat(last);
                if (err) return false;
                if (next >= 0xFFF8) break;
                last = next;
                ++have;
            }
        }

        while (have < need) {
            auto [cluster, cerr] = alloc_cluster();
            if (cerr) return false;

            if (last == 0) head = cluster;
            else if (!set_fat(last, cluster)) return false;

            last = cluster;
            ++have;
        }

        return true;
    }
public:
    inline unsigned disk_read(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_read(b, s, c); }
    inline unsigned disk_write(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_write(b, s, c); }
};

template<typename T>
class ClusterView : public SectorCache<T> {
    using SectorCache<T>::sector;
    using SectorCache<T>::invalidate;
    using SectorCache<T>::set_max_cache;

    u16 cluster_at(u16 cluster_start, size_t offset) {
        u16 clu = cluster_start;
        while (clu < 0xFFF8) {
            if (offset < (cluster_size(clu) * 512u)) return clu;
            offset -= (cluster_size(clu) * 512u);
            auto [next_clu, err] = get_fat(clu);
            if (err) break;
            clu = next_clu;
        }
        return 1; // invalid cluster
    }
    inline size_t cluster_size(u16 c) { return static_cast<T *>(this)->cluster_size(c); }
    inline u32 cluster_to_sector(u16 c) { return static_cast<T *>(this)->cluster_to_sector(c); }
    inline rtl::pair<u16, bool> get_fat(u16 cluster) { return static_cast<T *>(this)->get_fat(cluster); }
    inline bool grow(u16 &head, unsigned need) { return static_cast<T *>(this)->grow(head, need); }

    rtl::pair<u8 *, bool> ptr_of(u16 cluster, size_t offset, bool dirty) {
        auto c = cluster_at(cluster, offset);
        if (c == 1) return {0, true}; // invaild cluster

        u32 off = offset % (cluster_size(c) * 512u);
        u8 *p = sector(cluster_to_sector(c) + off / 512u, dirty);
        if (!p) return {0, true};

        return {p + off % 512, false};
    }

protected:
    ClusterView(): SectorCache<T>{} {}

    void init(size_t cache_size = 4) {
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

        u32 measure() const {
            u32 bytes = 0;
            u16 c = head;

            while (c >= 2 && c < 0xFFF8) {
                bytes += view->cluster_size(2) * 512u;
                auto [next, err] = view->get_fat(c);
                if (err) break;
                c = next;
            }

            return bytes;
        }

    public:
        Chain(ClusterView *v, u16 h): view{v}, head{h}, len{0} {
            len = measure();
        }

        u32 size() const { return len; }
        u16 first() const { return head; }

        HotFunc u8 operator [] (u32 offset) const {
            auto [p, err] = view->ptr(head, offset);
            return err ? 0 : *p;
        }

        HotFunc u8 &operator [] (u32 offset) {
            static u8 dummy = 0;

            auto [p, err] = view->ptr_mut(head, offset);
            return err ? dummy : *p;
        }

        bool ensure(u32 bytes) {
            const u32 per = view->cluster_size(2) * 512u;
            const u32 need = (bytes + per - 1) / per;

            if (!view->grow(head, need)) return false;
            if (bytes > len) len = bytes;
            return true;
        }
    };

    Chain chain(u16 head) { return Chain(this, head); }
};

#include "dirresolve.hpp"

class FAT16 final : public Cluster, public FATTable<FAT16>, public DirResolv<FAT16> {
    static constexpr size_t fat_cache_sectors = 8;
    static constexpr size_t data_cache_sectors = 16;

// disk info
    LogicalDisk *part;
    unsigned sec_per_clu; // sectors num
    unsigned clu0_sec_offset; // sector offset
    unsigned bytes_per_sector;
public:
    FAT16(LogicalDisk *part);
    ~FAT16() {}

    unsigned read(void *, unsigned, unsigned, unsigned) override;
    unsigned write(void *, unsigned, unsigned, unsigned) override;
    unsigned open(String filename) override;
    unsigned close(unsigned ) override;
    unsigned create(String) override;
    unsigned delet(String) override;
    void *mmap(unsigned, void *) override;
    unsigned list(unsigned, EntryList &) override;
    unsigned cmd(unsigned, String, void *argv, unsigned argc) override;
private:
    void set_filesystem_name(char *name);
    bool new_entry(u16 parent, const String &name, bool is_dir, u16 *out_cluster);
public:
    using FATTable<FAT16>::get_fat;
    using FATTable<FAT16>::grow;
    u32 cluster_to_sector(u16 cluster);
    size_t cluster_size() { return sec_per_clu; }
    unsigned disk_read(void *, unsigned, unsigned);
    unsigned disk_write(void *, unsigned, unsigned);
};

class FAT16conv : public Converter {
    FAT16 *fatfs;
public:
    MatchDegree touch(KernelObj *) override;
    void conv(KernelObj *) override;
};