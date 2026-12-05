#include <global/type.hpp>
#include <HL/utility>
#include <string>

template<typename T>
class DirResolv : public ClusterView<DirResolv<T>> {
protected:
    using ClusterView<DirResolv<T>>::init;
    using ClusterView<DirResolv<T>>::ptr;
    using ClusterView<DirResolv<T>>::get;
    using ClusterView<DirResolv<T>>::set;
    using ClusterView<DirResolv<T>>::dirptr;
    using ClusterView<DirResolv<T>>::dirptr_mut;

    size_t rootdir_sec_start = 0;
    size_t rootdir_sec_num = 0;

    DIR root_entry{};

    struct LongName {
        char text[256];
        unsigned used = 0;
        bool any = false;
        u8 sum = 0;

        void reset() {
            used = 0;
            any = false;
            sum = 0;
            text[0] = '\0';
        }

        bool empty() const { return !any; }
        u8 checksum() const { return sum; }
        const char *c_str() const { return text; }

        void feed(DIR *e) {
            const unsigned order = e->LFN.order_index & 0x1F;
            if (!order || order > 19) return;

            const unsigned base = (order - 1) * 13;
            if (base + 13 >= sizeof text) return;

            const u16 *chunks[3] = { e->LFN.first_name, e->LFN.next_name, e->LFN.final_name };
            const unsigned lens[3] = { 5, 6, 2 };

            unsigned at = base;
            bool stop = false;
            for (unsigned c = 0; c < 3; ++c) {
                for (unsigned i = 0; i < lens[c]; ++i) {
                    const u16 code = chunks[c][i];
                    if (stop) continue;
                    if (code == 0 || code == 0xFFFF) { stop = true; continue; }
                    text[at++] = (code < 0x80) ? static_cast<char>(code) : '?';
                }
            }

            if (at > used) {
                used = at;
                text[used] = '\0';
            }
            if (e->LFN.order_index & 0x40) sum = e->LFN.checksum;
            any = true;
        }
    };

    rtl::pair<DIR*, ifMatch> find_dir_entry(u16 cluster, String &&filename) {
        u16 index = 0;
        return find_dir_entry_at(cluster, rtl::move(filename), index);
    }

    rtl::pair<DIR*, ifMatch> find_dir_entry_at(u16 cluster, String &&filename, u16 &index) {
        index = 0;
        LocalDebugInfo(kout << filename << ' ' << cluster << '\n';)
        while (cluster != 0 || index < 512) {
            LocalDebugInfo(kout << '<' << cluster << ", " << index << ">\n";)
        // this condition means if root dir, only tranvese 512 entries, 
        // otherwise traverse until the end of cluster chain
            auto situation = match_entry(cluster, index, filename);
            switch (situation) {
            case ifMatch::MatchOne:{
                auto [p, err] = dirptr(cluster, index);
                if (err) return {p, ifMatch::NoCluster};
                else return {p, ifMatch::MatchOne};
            } break;
            case ifMatch::NotFound: {
                // loop
            } break;
            case ifMatch::BrokenDir: {
                return {nullptr, situation};
            } break;
            case ifMatch::NoCluster:
            default: {
                return {nullptr, situation};
            } break;
            }
        }
        return {nullptr, ifMatch::NotFound};
    }

    ifMatch match_entry(u16 cluster, u16& index, const String &filename) {
        auto [entry, err] = dirptr(cluster, index);
        if (err) return ifMatch::NoCluster;

        auto is_LFN_entry = [](DIR* e) {
            return static_cast<u8>(e->_8_3FN.attribute) == 0x0F;
        };
        
        const u8 head = static_cast<u8>(entry->_8_3FN.name[0]);
        if (head == 0x00 || head == 0xE5) {
            index++;
            return ifMatch::NotFound;
        }

        // LFN
        if (is_LFN_entry(entry)) {
            LongName long_name;

            while (true) {
                auto [e, err] = dirptr(cluster, index);
                if (err) return ifMatch::NoCluster;
                if (!is_LFN_entry(e)) break;
                if (static_cast<u8>(e->_8_3FN.name[0]) != 0xE5) long_name.feed(e);
                index++;
            }

            auto [sfn, err] = dirptr(cluster, index);
            if (err) return ifMatch::NoCluster;

            const u8 sfn_head = static_cast<u8>(sfn->_8_3FN.name[0]);
            if (sfn_head == 0x00) return ifMatch::NotFound;
            if (sfn_head == 0xE5) return ifMatch::NotFound;

            LocalDebugInfo(
                kout << "[LFN] '" << long_name.c_str() << "' vs '" << filename
                     << "' sum=" << (int)long_name.checksum()
                     << '/' << (int)calc_checksum(sfn->_8_3FN.name) << '\n';
            )

            if (!long_name.empty() &&
                long_name.checksum() == calc_checksum(sfn->_8_3FN.name) &&
                name_equal(String{long_name.c_str()}, filename))
                return ifMatch::MatchOne;

            return ifMatch::NotFound;
        }
        
        String short_name;
        for (auto ch : entry->_8_3FN.name) {
            if (ch == ' ') break;
            short_name += ch;
        }
        if (entry->_8_3FN.ext[0] != ' ') {
            short_name += '.';
            for (auto ch : entry->_8_3FN.ext) {
                if (ch == ' ') break;
                short_name += ch;
            }
        }
        
        DebugInfo(
        if (index < 8) {
            kout << "[FAT] " << (int)index << " '";
            for (auto ch : entry->_8_3FN.name) kout << ch;
            kout << "' '";
            for (auto ch : entry->_8_3FN.ext) kout << ch;
            kout << "' attr=" << (int)(u8)entry->_8_3FN.attribute
                 << " short='" << short_name << "' want='" << filename << "'\n";
        }
        )

        if (name_equal(short_name, filename)) return ifMatch::MatchOne;
        index++;
        return ifMatch::NotFound;
    }

    bool find_free_entry(u16 cluster, u16 &slot) {
        u16 index = 0;
        while (cluster != 0 || index < 512) {
            auto [e, err] = dirptr(cluster, index);
            if (err) return false;
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
            if (head == 0x00 || head == 0xE5) {
                slot = index;
                return true;
            }
            ++index;
        }
        return false;
    }

    bool dir_is_empty(u16 cluster) {
        u16 index = 0;
        while (cluster != 0 || index < 512) {
            auto [e, err] = dirptr(cluster, index);
            if (err) return true;
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
            if (head == 0x00) return true;
            if (head != 0xE5 && head != '.') return false;
            ++index;
        }
        return true;
    }

protected:
    DirResolv(): ClusterView<DirResolv<T>>{} {}
    ~DirResolv(){}
    void init(size_t rootdir_start, size_t rootdir_size, size_t cache_size = 4) {
        rootdir_sec_start = rootdir_start;
        rootdir_sec_num = rootdir_size;

        root_entry = DIR{};
        root_entry._8_3FN.attribute.dir = 1;
        root_entry._8_3FN.first_cluster_low = 0;

        ClusterView<DirResolv<T>>::init(cache_size);
    }

    rtl::pair<DIR*, DirResolvException> resolv_dir(String path) {
        u16 cluster = 0;
        u16 index = 0;
        return resolv_dir(rtl::move(path), cluster, index);
    }

    rtl::pair<DIR*, DirResolvException> resolv_dir(String path, u16 &dir_cluster, u16 &dir_index) {
        dir_cluster = 0;
        dir_index = 0;

        path.get_word('\\');
        if (path.empty()) {
            LocalDebugInfo(kout << "Got!";)
            return {&root_entry, DirResolvException::NoException};
        }

        auto [entry, err] = find_dir_entry_at(0u, path.get_word('\\'), dir_index);
        switch (err) {
        case ifMatch::MatchOne: {
            // done
        } break;
        case ifMatch::NotFound: {
            LocalDebugInfo(kout << "No Such File\n!";)
            return {nullptr, DirResolvException::FindFileFailed};
        } break;
        case ifMatch::NoCluster: {
            LocalDebugInfo(kout << "No Such Cluster\n";)
            return {nullptr, DirResolvException::ClusterMissFault};
        } break;
        case ifMatch::BrokenDir:
        default: {
            return {nullptr, DirResolvException::DirBrokenFault};
        } break;
        }

        while (!path.empty()) {
            LocalDebugInfo(kout << path << '\n';)
            if (!(entry->_8_3FN.attribute.dir)) {
                LocalDebugInfo(kout << "Not a Dir!";)
                return {nullptr, DirResolvException::AsDirectoryFailed};
            }
            dir_cluster = entry->_8_3FN.first_cluster_low;
            auto [next_entry, next_err] = find_dir_entry_at(
                dir_cluster,
                path.get_word('\\'),
                dir_index
            );
            if (next_err != ifMatch::MatchOne) {
                LocalDebugInfo(kout << "No Such File!";)
                return {nullptr, DirResolvException::FindFileFailed};
            }
            entry = next_entry;
        }
        LocalDebugInfo(kout << "Got!";)
        return {entry, DirResolvException::NoException};
    }
public:
    inline unsigned disk_read(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_read(b, s, c); }
    inline unsigned disk_write(void* b, u32 s, u32 c) { return static_cast<T *>(this)->disk_write(b, s, c); }
    inline u32 cluster_to_sector(u16 c) { 
        if (c == 0) return rootdir_sec_start;
        if (c == 1) return (u32)-1; // invalid cluster
        return static_cast<T *>(this)->cluster_to_sector(c); 
    }
    inline size_t cluster_size(u16 c) {
        if (c == 0) return rootdir_sec_num;
        if (c == 1) return 0; // invalid cluster
        return static_cast<T *>(this)->cluster_size();
    }
    inline rtl::pair<u16, bool> get_fat(u16 cluster) { return static_cast<T *>(this)->get_fat(cluster); }
    inline bool grow(u16 &head, unsigned need) { return static_cast<T *>(this)->grow(head, need); }
};
