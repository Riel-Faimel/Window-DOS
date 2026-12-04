#include "_DLS.hpp"
#include <WM/wm.hpp>

DLS* driverletterspace;

static void FSInfoPrint(String letter) {
    kout << "[CDM] +server [" << letter << ":]\n";
}

DLS::DLS(){ driverletterspace = this; }

void DLS::regist(Cluster *clu, String le){
    String letter;
    if (le == String{}) {
        letter = {};
        unsigned count = did_count;
        for (unsigned i = 0;count && i < 11881376 /*  26^5 */;i++) {
            char ch = count % 26;
            letter.append(ch+'A');
            count /= 26;
        }
    }
    else { letter = le; }

    space.append(DriveInfo{clu, did_count, letter});
    did_count++;
    FSInfoPrint(letter);
}

unsigned DLS::open(CDMHandle *win, String file_path){
    if (!win) return static_cast<unsigned>(-1);

    if (win->clu_handle) {
        return ClusterDeviceManagerDefination_OpenErrorCode_NotCloseHandler;
    }

    auto path_part = file_path.split(':');
    if (path_part.size() < 2) return ClusterDeviceManagerDefination_OpenErrorCode_NoSuchDisk;
    for (auto [driver, id, letter] : space) {
        if (letter == path_part[0]) {
            auto handle = driver->open(path_part[1]);
            if (handle > (unsigned)-64) return handle; // FS error

            win->clu_id = id;
            win->clu_handle = handle;
            return 0;
        }
    }
    kout << "[DLS] No Such Disk\n";
    return ClusterDeviceManagerDefination_OpenErrorCode_NoSuchDisk; // no such disk
}

unsigned DLS::close(CDMHandle *win){
    if (!win || !win->clu_handle) return static_cast<unsigned>(-1);

    const unsigned handle = win->clu_handle;
    Cluster *driver = search_disk(win);

    win->clu_handle = 0;

    if (!driver) return static_cast<unsigned>(-1);
    return driver->close(handle);
}

unsigned DLS::read(void *buf, CDMHandle *h, unsigned byte_offset, unsigned byte_read){
    if (auto d = search_disk(h);d)
    return d->read(buf, h->clu_handle, byte_offset, byte_read);
    else return -1;
}

unsigned DLS::write(void *buf, CDMHandle *h, unsigned byte_offset, unsigned byte_write){
    if (auto d = search_disk(h);d)
    return d->write(buf, h->clu_handle, byte_offset, byte_write);
    else return -1;
}

unsigned DLS::create(CDMHandle *h, String s){
    if (auto d = search_disk(h);d)
    return d->create(s);
    else return (unsigned)-1;
}

unsigned DLS::del(CDMHandle *h, String s){
    if (auto d = search_disk(h);d)
    return d->delet(s);
    else return (unsigned)-1;
}

rtl::array<Cluster::entry> DLS::list(CDMHandle *h){
    if (auto d = search_disk(h);d)
    return d->list(h->clu_handle);
    else return {};
}

unsigned DLS::cmd(CDMHandle *h, unsigned n, String s, void *argv, unsigned argc){
    if (auto d = search_disk(h);d)
    return d->cmd(n, s, argv, argc);
    else return -1;
}

void *DLS::mmap(CDMHandle *h, void *nice_address = nullptr) {
    if (auto d = search_disk(h);d)
    return d->mmap(h->clu_handle, nice_address);
    else return nullptr;
}

Cluster *DLS::search_disk(CDMHandle *h) {
    if (h)
    for (auto [driver, id, letter] : space)
    if (h->clu_id == id)
    return driver;
    return nullptr;
}
