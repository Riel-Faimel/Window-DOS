#pragma GCC optimize("Os")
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
        probe.kind = static_cast<u8>(Cluster::FileKind::directory);
        probe.su_start = 0;

        kout << "[FAT] list(root):\n";
        for (auto &e : list(reinterpret_cast<unsigned>(&probe))) {
            kout << "  '" << e.name << "' kind=" << (int)e.kind
                 << " size=" << (int)e.size << '\n';
        }
        kout << "[FAT] read(dir)=" << read(nullptr, reinterpret_cast<unsigned>(&probe), 0, 1)
             << " write(dir)=" << write(nullptr, reinterpret_cast<unsigned>(&probe), 0, 1)
             << '\n';
    )

    return;
}

unsigned FAT16::create(String path) {
    const char *seg = path.c_str();
    while (*seg == '\\') ++seg;

    u16 cluster = 0;

    for (;;) {
        const char *end = seg;
        while (*end && *end != '\\') ++end;

        String part(const_cast<char *>(seg), static_cast<unsigned>(end - seg));

        if (*end == '\0') {
            if (part.empty()) return (unsigned)-1;
            return new_entry(cluster, part, false, nullptr) ? 0 : (unsigned)-1;
        }

        if (!part.empty()) {
            auto [entry, err] = find_dir_entry(cluster, String{part});
            if (err == ifMatch::MatchOne) {
                if (!entry->_8_3FN.attribute.dir) return (unsigned)-1;
                cluster = entry->_8_3FN.first_cluster_low;
            } else if (err == ifMatch::NotFound) {
                u16 made = 0;
                if (!new_entry(cluster, part, true, &made)) return (unsigned)-1;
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

    for (;;) {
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
    DirResolv<FAT16>::flush();

    if (first >= 2) {
        free_chain(first);
        FATTable<FAT16>::flush();
    }

    return 0;
}

unsigned FAT16::open(String filename) {
    auto [entry, err] = resolv_dir(filename);
    switch (err) {
    case DirResolvException::NoException: {
        LocalDebugInfo(
            kout << "[OPEN] '" << filename << "' attr="
                 << (int)static_cast<u8>(entry->_8_3FN.attribute)
                 << " clu=" << (int)entry->_8_3FN.first_cluster_low
                 << " kind=" << (int)kind_of(entry) << '\n';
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
        fi->kind = kind_of(entry);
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
    if (fi->kind != static_cast<u8>(Cluster::FileKind::file)) return (unsigned)-1;

    const unsigned file_size = static_cast<unsigned>(fi->su_num);
    if (byte >= file_size) return 0;
    if (count > file_size - byte) count = file_size - byte;

    u16 handle = static_cast<u16>(fi->su_start);
    if (handle == 0 || handle == 1) return -1;

    auto total_sector_skip_num = byte / bytes_per_sector;
    auto in_sector_bytes_skip_num = byte % bytes_per_sector;

    auto cluster_skip_num = total_sector_skip_num / cluster_size();
    auto in_cluster_sector_skip_num = total_sector_skip_num % cluster_size();

    u16 reading_clu = handle;
    for (; cluster_skip_num > 0; cluster_skip_num--) {
        auto [next_clu, err] = get_fat(reading_clu);
        if (err) return -1;
        reading_clu = next_clu;
    }
    
    // head read
    auto start_sector = cluster_to_sector(reading_clu) + in_cluster_sector_skip_num;
    u32 bytes_read = 0;
    u8 *buf_ptr = static_cast<u8 *>(buf);

    if (in_sector_bytes_skip_num) {
        u8 tmp_buf[bytes_per_sector];
        disk_read(tmp_buf, start_sector, 1);
        u32 copy_len = min(bytes_per_sector - in_sector_bytes_skip_num, count);
        __builtin_memcpy(buf_ptr, tmp_buf + in_sector_bytes_skip_num, copy_len);
        buf_ptr += copy_len;
        bytes_read += copy_len;
        start_sector++;
    }

    // body read
    u32 remaining = count - bytes_read;
    u32 full_sectors = remaining / bytes_per_sector;
    u32 tail_bytes = remaining % bytes_per_sector;

    while (full_sectors > 0) {
        u32 sectors_in_cur_cluster = cluster_size() - (start_sector - cluster_to_sector(reading_clu));
        u32 sectors_to_read = min(full_sectors, sectors_in_cur_cluster);
        
        disk_read(buf_ptr, start_sector, sectors_to_read);
        buf_ptr += sectors_to_read * bytes_per_sector;
        bytes_read += sectors_to_read * bytes_per_sector;
        full_sectors -= sectors_to_read;
        start_sector += sectors_to_read;

        if (full_sectors > 0) {
            auto [next_clu, err] = get_fat(reading_clu);
            if (err) return -1;
            reading_clu = next_clu;
            start_sector = cluster_to_sector(reading_clu);
        }
    }

    // tail read
    if (tail_bytes > 0) {
        u8 tmp_buf[bytes_per_sector];
        disk_read(tmp_buf, start_sector, 1);
        __builtin_memcpy(buf_ptr, tmp_buf, tail_bytes);
        bytes_read += tail_bytes;
    }

    return bytes_read;
}

HotFunc unsigned FAT16::write(void *buf, unsigned h, unsigned byte, unsigned count) {
    auto *fi = reinterpret_cast<FileInfo *>(h);
    if (!buf || !count || !fi) return (unsigned)-1;
    if (fi->kind != static_cast<u8>(Cluster::FileKind::file)) return (unsigned)-1;

    const unsigned size = static_cast<unsigned>(fi->su_num);
    if (byte >= size) return 0;
    if (count > size - byte) count = size - byte;

    u16 cluster = static_cast<u16>(fi->su_start);
    if (cluster == 0 || cluster == 1) return (unsigned)-1;

    const unsigned per_cluster = cluster_size() * 512u;
    unsigned skip = byte / per_cluster;
    unsigned in_cluster = byte % per_cluster;

    for (; skip; --skip) {
        auto [next, err] = get_fat(cluster);
        if (err || next >= 0xFFF8) return 0;
        cluster = next;
    }

    const u8 *src = static_cast<const u8 *>(buf);
    unsigned done = 0;
    while (done < count) {
        auto [p, err] = DirResolv<FAT16>::ptr_mut(cluster, in_cluster);
        if (err) break;

        unsigned room = 512u - (in_cluster % 512u);
        if (room > count - done) room = count - done;

        for (unsigned i = 0; i < room; ++i) p[i] = src[done + i];
        done += room;
        in_cluster += room;

        if (in_cluster >= per_cluster) {
            auto [next, ferr] = get_fat(cluster);
            if (ferr || next >= 0xFFF8) break;
            cluster = next;
            in_cluster = 0;
        }
    }

    DirResolv<FAT16>::flush();
    return done;
}

bool FAT16::new_entry(u16 parent, const String &name, bool is_dir, u16 *out_cluster) {
    char fname[11];
    if (!make_83(name, fname)) return false;

    auto [exist, eerr] = find_dir_entry(parent, String{name});
    if (eerr != ifMatch::NotFound) return false;

    u16 slot = 0;
    if (!find_free_entry(parent, slot)) return false;

    u16 cluster = 0;
    if (is_dir) {
        auto [c, cerr] = alloc_cluster();
        if (cerr) return false;
        cluster = c;

        const unsigned bytes = cluster_size() * 512u;
        for (unsigned at = 0; at < bytes; at += 512u) {
            auto [p, perr] = DirResolv<FAT16>::ptr_mut(cluster, at);
            if (perr) return false;
            for (unsigned i = 0; i < 512u; ++i) p[i] = 0;
        }
    }

    auto [entry, werr] = dirptr_mut(parent, slot);
    if (werr) return false;

    u8 *raw = reinterpret_cast<u8 *>(entry);
    for (unsigned i = 0; i < sizeof(DIR); ++i) raw[i] = 0;

    for (unsigned i = 0; i < 8; ++i) entry->_8_3FN.name[i] = fname[i];
    for (unsigned i = 0; i < 3; ++i) entry->_8_3FN.ext[i] = fname[8 + i];
    entry->_8_3FN.attribute.dir = is_dir ? 1 : 0;
    entry->_8_3FN.attribute.archive = is_dir ? 0 : 1;
    entry->_8_3FN.first_cluster_low = cluster;
    entry->_8_3FN.file_size = 0;

    FATTable<FAT16>::flush();
    DirResolv<FAT16>::flush();

    if (out_cluster) *out_cluster = cluster;
    return true;
}

rtl::array<Cluster::entry> FAT16::list(unsigned h) {
    rtl::array<Cluster::entry> out;
    auto *fi = reinterpret_cast<FileInfo *>(h);
    if (!fi) return out;

    const bool is_dir = fi->kind == static_cast<u8>(Cluster::FileKind::directory);

    out.append({
        fi->name,
        static_cast<size_t>(fi->su_num),
        is_dir ? Cluster::FileKind::directory : Cluster::FileKind::file
    });

    if (!is_dir) return out;

    const u16 first = static_cast<u16>(fi->su_start);
    LongName long_name;

    for (u16 index = 0; ; ++index) {
        auto [e, err] = dirptr(first, index);
        if (err) break;
        const u8 head = static_cast<u8>(e->_8_3FN.name[0]);
        if (head == 0x00) break;
        if (head == 0xE5 || head == '.') { long_name.reset(); continue; }

        const u8 attr = static_cast<u8>(e->_8_3FN.attribute);
        if (attr == 0x0F) { long_name.feed(e); continue; }
        if (attr & 0x08) { long_name.reset(); continue; }

        String name = short_name(e);
        if (!long_name.empty() && long_name.checksum() == calc_checksum(e->_8_3FN.name))
            name = String{long_name.c_str()};
        long_name.reset();

        out.append({
            name,
            (attr & 0x10) ? 0u : e->_8_3FN.file_size,
            (attr & 0x10) ? Cluster::FileKind::directory : Cluster::FileKind::file
        });
    }
    return out;
}

unsigned FAT16::cmd(unsigned cmd_id, String param, void *, unsigned ){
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