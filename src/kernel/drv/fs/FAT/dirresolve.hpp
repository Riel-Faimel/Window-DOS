#include <global/type.hpp>
#include <HL/utility>
#include <string>

namespace {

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


    rtl::pair<DIR*, ifMatch> find_dir_entry(u16 cluster, String &&filename) {
        u16 index = 0;
        return find_dir_entry_at(cluster, rtl::move(filename), index);
    }

    rtl::pair<DIR*, ifMatch> find_dir_entry_at(u16 cluster, String &&filename, u16 &index) {
        index = 0;

        const _83Name want83{filename};
        const LFN want{filename};

        LocalDebugInfo(kout << filename << ' ' << cluster << '\n';)
        while (cluster != 0 || index < 512) {
            LocalDebugInfo(kout << '<' << cluster << ", " << index << ">\n";)
        // this condition means if root dir, only tranvese 512 entries, 
        // otherwise traverse until the end of cluster chain
            auto situation = match_entry(cluster, index, want83, want);
            switch (situation) {
            case ifMatch::MatchOne:{
                auto [p, err] = dirptr(cluster, index);
                if (err) return {p, ifMatch::NoCluster};
                else return {p, ifMatch::MatchOne};
            } break;
            case ifMatch::NotFound: {
                // loop
            } break;
            case ifMatch::End: {
                // 目录结束标记：后面不会再有有效项
                return {nullptr, ifMatch::NotFound};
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

    ifMatch match_entry(u16 cluster, u16& index, const _83Name &want83, const LFN &want) {
        auto [entry, err] = dirptr(cluster, index);
        if (err) return ifMatch::NoCluster;

        auto is_LFN_entry = [](DIR* e) {
            return static_cast<u8>(e->_8_3FN.attribute) == 0x0F;
        };
        
        const u8 head = static_cast<u8>(entry->_8_3FN.name[0]);
        if (head == 0x00) {
            // 目录结束：不再往后扫，否则子目录会一路读到簇链尾并报 NoCluster
            return ifMatch::End;
        }
        if (head == 0xE5) {
            index++;
            return ifMatch::NotFound;
        }

        // LFN
        if (is_LFN_entry(entry)) {
            LFN long_name;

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
            if (sfn_head == 0x00) return ifMatch::End;
            if (sfn_head == 0xE5) return ifMatch::NotFound;

            LocalDebugInfo(
                kout << "[LFN] '" << static_cast<String>(long_name) << "' vs '"
                     << static_cast<String>(want)
                     << "' sum=" << (int)long_name.checksum()
                     << '/' << (int)_83Name{sfn}.checksum() << '\n';
            )

            if (!long_name.empty() &&
                long_name.checksum() == _83Name{sfn}.checksum() &&
                long_name == want)
                return ifMatch::MatchOne;

            return ifMatch::NotFound;
        }
        
        const String short_name = static_cast<String>(_83Name{entry});
        
        DebugInfo(
        if (index < 8) {
            kout << "[FAT] " << (int)index << " '";
            for (auto ch : entry->_8_3FN.name) kout << ch;
            kout << "' '";
            for (auto ch : entry->_8_3FN.ext) kout << ch;
            kout << "' attr=" << (int)(u8)entry->_8_3FN.attribute
                 << " short='" << short_name << "' want='" << static_cast<String>(want83) << "'\n";
        }
        )

        if (_83Name{entry} == want83) return ifMatch::MatchOne;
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

}
