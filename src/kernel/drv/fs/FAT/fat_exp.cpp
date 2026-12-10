#pragma GCC optimize("Os")

#include "fat_volume.hpp"
#include "FAT16/fat16.hpp"
#include "FAT12/fat12.hpp"
#include <interface/hardev/drvhead.hpp>
#include <mdk/manager>

namespace {

class FATconv : public Converter {
    Cluster *fatfs = nullptr;
public:
    MatchDegree touch(KernelObj *obj) override {
        auto *ldisk = dynamic_cast<LogicalDisk *>(obj);
        if (!ldisk) return MatchDegree::Unknow;

        auto [geo, degree] = FatGeometry::read(ldisk);
        if (degree != MatchDegree::Match) return degree;

        class Pending {
            Cluster *p = nullptr;
        public:
            ~Pending() { delete p; }
            void reset(Cluster *v) { delete p; p = v; }
            Cluster *release() { Cluster *v = p; p = nullptr; return v; }
        } pending;

        try {
            if (geo.kind == FatKind::FAT12)
                pending.reset(new FAT12{ldisk, geo});
            else if (geo.kind == FatKind::FAT16)
                pending.reset(new FAT16{ldisk, geo});
            else
                return MatchDegree::MatchBad;
        } catch (const exception::FAT16 &e) {
            if (e.is_model())
                throw exception::FAT16{e.fault, e.cluster, e.index};
            return MatchDegree::MatchBad;
        } catch (const exception::CDMMod &) {
            return MatchDegree::MatchBad;
        }

        fatfs = pending.release();
        return MatchDegree::Match;
    }

    void conv(KernelObj *) override {
        driverletterspace.regist(fatfs);
    }
};

}

InsideModuleRecord KrnlObj head_conv { []() -> Converter *{ return new FATconv; } };

/*
static void format_fat_fs(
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
    unsigned R, F, D, C; // Reserved, FAT, DataStart, ClusterNum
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
*/