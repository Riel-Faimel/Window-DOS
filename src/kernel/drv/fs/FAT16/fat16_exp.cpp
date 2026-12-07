#pragma GCC optimize("O2")
#include "fat16.hpp"

InsideModuleRecord KrnlObj head_conv { []() -> Converter *{ return new FAT16conv; } };

FAT16::FAT16(LogicalDisk *part_init):
FATTable{}, DirResolv{}, part{part_init}{
    BPB bpb;
    part->read(bpb.buf, 0, 0, 1);
    if(
        bpb.boot_sector_sign == 0xAA55 &&
        bpb.root_entry_num == 512
    ){
        sec_per_clu = bpb.sectors_per_cluster;
        if(bpb.sector_per_fat_table <= 0) throw -2;
    }else throw -1;

// formated
    /**
     * TODO:
     * new FAT table in memory
     * read FAT table from disk
     * check FAT1, FAT2
     * 
     * if error: back to FAT2
     */
    DebugInfo(
    kout << "[FAT] res=" << bpb.reserved_sectors
         << " nfat=" << (int)bpb.fat_table_count << " spf=" << bpb.sector_per_fat_table
         << " rootent=" << bpb.root_entry_num << '\n';
    )
    auto rootdir_sector_start = bpb.reserved_sectors + bpb.fat_table_count * bpb.sector_per_fat_table;
    auto rootdir_sector_size = (bpb.root_entry_num * sizeof(DIR) + bpb.bytes_per_sector - 1) / bpb.bytes_per_sector;

    bytes_per_sector = bpb.bytes_per_sector;
    sec_per_clu = bpb.sectors_per_cluster;
    clu0_sec_offset = rootdir_sector_start + rootdir_sector_size - 2 * sec_per_clu;

    FATTable::init(bpb.reserved_sectors, bpb.sector_per_fat_table, fat_cache_sectors);
    DirResolv::init(rootdir_sector_start, rootdir_sector_size, data_cache_sectors);

    LocalDebugInfo(
        FileInfo probe{};
        probe.attr = Cluster::attr_directory;
        probe.su_start = 0;

        kout << "[FAT] list(root):\n";
        for (auto &e : list(reinterpret_cast<unsigned>(&probe))) {
            kout << "  '" << e.name << "' attr=" << e.attr
                 << " size=" << (int)e.size << '\n';
        }
        kout << "[FAT] read(dir)=" << read(nullptr, reinterpret_cast<unsigned>(&probe), 0, 1)
             << " write(dir)=" << write(nullptr, reinterpret_cast<unsigned>(&probe), 0, 1)
             << '\n';
    )

    return;
}

unsigned FAT16::create(String path, u32 attr) {
    const char *seg = path.c_str();
    while (*seg == '\\') ++seg;

    u16 cluster = 0;

    while(1) {
        const char *end = seg;
        while (*end && *end != '\\') ++end;

        String part(const_cast<char *>(seg), static_cast<unsigned>(end - seg));

        if (*end == '\0') {
            if (part.empty()) return (unsigned)-1;
            return new_entry(cluster, part, attr, nullptr) ? 0 : (unsigned)-1;
        }

        if (!part.empty()) {
            auto [entry, err] = find_dir_entry(cluster, String{part});
            if (err == ifMatch::MatchOne) {
                if (!entry->_8_3FN.attribute.dir) return (unsigned)-1;
                cluster = entry->_8_3FN.first_cluster_low;
            } else if (err == ifMatch::NotFound) {
                u16 made = 0;
                if (!new_entry(cluster, part, attr_directory, &made)) return (unsigned)-1;
                cluster = made;
            } else {
                return (unsigned)-1;
            }
        }

        seg = end + 1;
        while (*seg == '\\') ++seg;
    }
}

unsigned FAT16::delet(String path) {
    const char *seg = path.c_str();
    while (*seg == '\\') ++seg;

    u16 cluster = 0;
    const char *leaf = seg;
    unsigned leaf_len = 0;

    while(1) {
        const char *end = seg;
        while (*end && *end != '\\') ++end;

        if (*end == '\0') {
            leaf = seg;
            leaf_len = static_cast<unsigned>(end - seg);
            break;
        }

        String part(const_cast<char *>(seg), static_cast<unsigned>(end - seg));
        if (!part.empty()) {
            auto [entry, err] = find_dir_entry(cluster, String{part});
            if (err != ifMatch::MatchOne) return (unsigned)-1;
            if (!entry->_8_3FN.attribute.dir) return (unsigned)-1;
            cluster = entry->_8_3FN.first_cluster_low;
        }

        seg = end + 1;
        while (*seg == '\\') ++seg;
    }

    if (!leaf_len) return (unsigned)-1;

    String name(const_cast<char *>(leaf), leaf_len);
    u16 index = 0;
    auto [entry, err] = find_dir_entry_at(cluster, rtl::move(name), index);
    if (err != ifMatch::MatchOne) return (unsigned)-1;

    if (entry->_8_3FN.attribute.dir) {
        if (!dir_is_empty(entry->_8_3FN.first_cluster_low)) return (unsigned)-1;
    }

    const u16 first = entry->_8_3FN.first_cluster_low;

    auto [m, merr] = dirptr_mut(cluster, index);
    if (merr) return (unsigned)-1;
    m->_8_3FN.name[0] = 0xE5;

    if (first >= 2) {
        free_chain(first);
    }

    return 0;
}

unsigned FAT16::open(String filename) {
    u16 dir_cluster = 0;
    u16 dir_index = 0;
    auto [entry, err] = resolv_dir(filename, dir_cluster, dir_index);
    switch (err) {
    case DirResolvException::NoException: {
        LocalDebugInfo(
            kout << "[OPEN] '" << filename << "' attr="
                 << (int)static_cast<u8>(entry->_8_3FN.attribute)
                 << " clu=" << (int)entry->_8_3FN.first_cluster_low
                 << " attr=" << static_cast<u32>(*reinterpret_cast<const u8 *>(&entry->_8_3FN.attribute)) << '\n';
        )

        auto *fi = new FileInfo{
            DiskInfo{
                .su_start {entry->_8_3FN.first_cluster_low},
                .su_num {entry->_8_3FN.file_size},
                .su_size {1}
            },
            filename, entry->_8_3FN.Creation_Date,
            entry->_8_3FN.Creation_time_in_hour_minute_second,
            entry->_8_3FN.Last_modification_date,
            entry->_8_3FN.Last_modification_time,
            entry->_8_3FN.Last_access_Date,
            entry->_8_3FN.attribute, 0
        };
        fi->attr = static_cast<u32>(*reinterpret_cast<const u8 *>(&entry->_8_3FN.attribute));
        fi->dir_cluster = dir_cluster;
        fi->dir_index = dir_index;
        return reinterpret_cast<unsigned>(fi);
    } break;
    case DirResolvException::FindFileFailed: {
        DebugInfo(kout << "[FAT] not found\n";)
    } break;
    case DirResolvException::AsDirectoryFailed:
    default: {
        LocalDebugInfo(kout << "Failed\n";)
        return (unsigned)-2;
    } break;
    case DirResolvException::ClusterMissFault: {
        DebugInfo(kout << "[FAT] no cluster\n";)
    } break;
    case DirResolvException::DirBrokenFault: {
        LocalDebugInfo(kout << "Fault\n";)
        return (unsigned)-1;
    } break;
    }
    return (unsigned)-1;
}

unsigned FAT16::close(unsigned h) {
    if (h) delete reinterpret_cast<FileInfo *>(h);
    return 0;
}

HotFunc unsigned FAT16::read(void *buf, unsigned h, unsigned byte, unsigned count) {
    auto *fi = reinterpret_cast<FileInfo *>(h);
    if (!fi) return (unsigned)-1;
    if (fi->attr & Cluster::attr_directory) return (unsigned)-1;

    const unsigned file_size = static_cast<unsigned>(fi->su_num);
    if (byte >= file_size) return 0;
    if (count > file_size - byte) count = file_size - byte;

    const u16 head = static_cast<u16>(fi->su_start);
    if (head < 2) return (unsigned)-1;

    const auto file = chain(head);
    u8 *dst = static_cast<u8 *>(buf);
    for (unsigned i = 0; i < count; ++i) dst[i] = file[byte + i];

    return count;
}

HotFunc unsigned FAT16::write(void *buf, unsigned h, unsigned byte, unsigned count) {
    auto *fi = reinterpret_cast<FileInfo *>(h);
    if (!buf || !count || !fi) return (unsigned)-1;
    if (fi->attr & Cluster::attr_directory) return (unsigned)-1;

    const unsigned end = byte + count;
    if (end < byte) return (unsigned)-1;

    const unsigned size = static_cast<unsigned>(fi->su_num);
    auto file = chain(static_cast<u16>(fi->su_start));

    if (end > size && !file.ensure(end)) return (unsigned)-1;

    for (unsigned i = size; i < byte; ++i) file[i] = 0;

    const u8 *src = static_cast<const u8 *>(buf);
    for (unsigned i = 0; i < count; ++i) file[byte + i] = src[i];

    if (end > size) {
        fi->su_num = u64{end};
        fi->su_start = file.first();

        auto [entry, err] = dirptr_mut(fi->dir_cluster, fi->dir_index);
        if (err) return (unsigned)-1;
        entry->_8_3FN.first_cluster_low = file.first();
        entry->_8_3FN.file_size = end;
    }

    return count;
}

bool FAT16::new_entry(u16 parent, const String &name, u32 attr, u16 *out_cluster) {
    const _83Name fname{name};
    if (!fname.valid()) return false;

    auto [exist, eerr] = find_dir_entry(parent, String{name});
    if (eerr != ifMatch::NotFound) return false;

    u16 slot = 0;
    if (!find_free_entry(parent, slot)) return false;

    u16 cluster = 0;
    if (attr & attr_directory) {
        auto [c, cerr] = alloc_cluster();
        if (cerr) return false;
        cluster = c;

        auto dir = chain(cluster);
        for (u32 i = 0; i < dir.size(); ++i) dir[i] = 0;
    }

    auto [entry, werr] = dirptr_mut(parent, slot);
    if (werr) return false;

    u8 *raw = reinterpret_cast<u8 *>(entry);
    for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;

    for (unsigned i = 0; i < 8; ++i) entry->_8_3FN.name[i] = fname.raw()[i];
    for (unsigned i = 0; i < 3; ++i) entry->_8_3FN.ext[i] = fname.raw()[8 + i];
    *reinterpret_cast<u8 *>(&entry->_8_3FN.attribute) = static_cast<u8>(attr) | ((attr & Cluster::attr_directory) ? 0x00 : 0x20);
    entry->_8_3FN.first_cluster_low = cluster;
    entry->_8_3FN.file_size = 0;

    if (out_cluster) *out_cluster = cluster;
    return true;
}

HotFunc Cluster::EntryList FAT16::list(unsigned h) {
    auto *fi = reinterpret_cast<FileInfo *>(h);
    if (!fi) return Cluster::EntryList{};

    rtl::array<entry> scan;
    scan.append({fi->name, static_cast<size_t>(fi->su_num), fi->attr});

    if (fi->attr & Cluster::attr_directory) {
        const u16 first = static_cast<u16>(fi->su_start);
        LFN long_name;

        for (u16 index = 0; ; ++index) {
            auto [e, err] = dirptr(first, index);
            if (err) break;
            const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
            if (head == 0x00) break;
            if (head == 0xE5 || head == '.') { long_name.reset(); continue; }

            const u8 raw_attr = static_cast<u8>(e->_8_3FN.attribute);
            if (raw_attr == 0x0F) { long_name.feed(e); continue; }
            if (raw_attr & 0x08) { long_name.reset(); continue; }

            String name = static_cast<String>(_83Name{e});
            if (!long_name.empty() && long_name.checksum() == _83Name{e}.checksum())
                name = static_cast<String>(long_name);

            scan.append({
                rtl::move(name),
                (raw_attr & 0x10) ? 0u : e->_8_3FN.file_size,
                static_cast<u32>(raw_attr)
            });

            long_name.reset();
        }
    }

    Cluster::EntryList out{scan.size()};
    for (auto &e : scan) out.append(rtl::move(e));

    return out;
}

void FAT16::status() {
}

unsigned FAT16::control(unsigned cmd_id, String param, void *, unsigned ){
    switch (cmd_id) {
    case 0:
        set_filesystem_name(param.c_str());
        return 0;
    default:
        return 0;
    }
}

void *FAT16::mmap(unsigned h, void *nice_address) {
    auto fip = (FileInfo *)(h);
    auto file_size = fip->su_num;
    if (nice_address) {
        // I not care [doge]
    }
    auto buf = new u8 [file_size];
    auto bytes_read = read(buf, h, 0, file_size);
    if (bytes_read != file_size) {
        delete []buf;
        return nullptr;
    }
    return buf;
}

u32 FAT16::cluster_to_sector(u16 cluster) {
    return cluster * sec_per_clu + clu0_sec_offset;
}
unsigned FAT16::disk_write(void *buf, unsigned sector, unsigned count) {
    return part->write(buf, sector, 0, count);
}
unsigned FAT16::disk_read(void *buf, unsigned sector, unsigned count) {
    auto re = part->read(buf, sector, 0, count);
    DebugInfo(
        u8 *p = static_cast<u8 *>(buf);
        kout << "[RD] lba=" << sector << " n=" << count << " -> " << re << " :";
        for (unsigned i = 0; i < 8; i++) { kout.hex(p[i]); kout.ch(' '); }
        kout << '\n';
    )
    return re;
}

void FAT16::set_filesystem_name(char *name) {
    for (int i = 0; i < 8; i++) {
        if (name[i] == '\0') break;
    }
}

void format_fat_fs(
    LogicalDisk *part, size_t cluster_size
){
    BPB bpb;
    for(unsigned i = 0;i < 256;i++){
        bpb.buf[i] = 0;
    }
    bpb.jmp[0] = 0xEB;
    bpb.jmp[1] = 0x3C;
    bpb.jmp[2] = 0x90; //fixed
    
    for(unsigned i = 0;i < 8 && "WINDOS0.1"[i];i++){
        bpb.oem[i] = "WINDOS0.1"[i];
    }
    
    auto info = part->info({});

    bpb.bytes_per_sector = 512;//fixed
    bpb.sectors_per_cluster= cluster_size;
    bpb.reserved_sectors = 1;
    bpb.fat_table_count = 2;
    bpb.root_entry_num = 512; //fixed
    bpb.total_sectors_16 = (info->su_num > 65536u) ? 0 : info->su_num;
    bpb.medis_type_descriptor = 0xF8; //hdd
    bpb.sector_per_fat_table = 0;
    bpb.sectors_per_track = 63; //hdd
    bpb.num_heads = 16;
    bpb.total_sectors_32 = (info->su_num < 65536u) ? 0 : info->su_num;
    bpb.drive_number = 0x80;
    bpb.reserved2 = 0; //fixed
    bpb.boot_sign = 0x29; //extra, 0x28 for not extra
    bpb.volume_id = 0x20260213;
    
    for(unsigned i = 0;i < 11 && "Riel FAT16"[i];i++){
        bpb.volume_label[i] = "Riel FAT16"[i];
    }
    for(unsigned i = 0;i < 8 && "FAT16 "[i];i++){
        bpb.fs_type[i] = "FAT16 "[i];
    }
    
    for(unsigned i = 0;i < 448;i++){
        bpb.boot_code[i] = 0;
    }
    
    bpb.boot_sector_sign = 0xAA55;

    unsigned S = cluster_size;
    unsigned T = info->su_num; // total sectors
    unsigned R, F/*, D, C*/; // Reserved, FAT, DataStart, ClusterNum
    R = 1;
    F = 1;
    unsigned F_ = F;
    unsigned R_ = R;
    while(true){
        F_ = F;
        F = (T - R - 2 * F - 32 + 256 * S - 1)/(256 * S);
        if(F != F_)continue;
        R_ = R;
        R = (2 * F + 32) % S ? S - ((2 * F + 32) % S) : 1;
        if(R != R_)continue;
        break;
    }
    // D = R + 2 * F + 32;
    // C = (T - D) / S;
    // auto cluster0sector_id = D / S;
    bpb.reserved_sectors = R;
    bpb.sector_per_fat_table = F;
    part->write(bpb.buf, 0, 0, 1);
    
    // clear FAT
    unsigned short fat[256];
    for(int i = 0;i < 256;i++) fat[i] = 0;
    fat[0] = 0xFFF8;
    fat[1] = 0xFFFF;
    part->write(fat, 0, R, 1);
    part->write(fat, 0, R + F, 1);
    fat[0] = 0;
    fat[1] = 0;
    for(unsigned i = 1;i < F;i++){
        part->write(fat, 0, R + i, 1);
        part->write(fat, 0, R + F + i, 1);
    }

    // set volume label
    unsigned char *root = reinterpret_cast<unsigned char *>(fat);
    for(int i = 0;i < 11;i++)root[i] = bpb.volume_label[i];
    root[11] = 0x08;
    part->write((unsigned short *)root, 0, R + 2*F, 1);
    for(int i = 0;i <= 11;i++)root[i] = 0;
    for(int i = 1;i < 32;i++){
        part->write((unsigned short *)root, 0, R + 2 * F + i, 1);
    }
    return;
}



Converter::MatchDegree FAT16conv::touch(KernelObj *obj) {
    auto *ldisk = dynamic_cast<LogicalDisk *>(obj);
    if (!ldisk) return MatchDegree::Unknow;

    try {
        fatfs = new FAT16{ldisk};
    } catch(int err) {
        if (err == -1) return MatchDegree::Unknow;
        else if (err == -2) return MatchDegree::MatchBad;
    }
    return MatchDegree::Match;
}

void FAT16conv::conv(KernelObj *) {
    driverletterspace->regist(fatfs);
}