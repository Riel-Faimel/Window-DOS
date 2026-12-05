#include "_DLS.hpp"

DLS* driverletterspace;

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

DLS::File *DLS::find_handle(unsigned clu_id, unsigned clu_handle) {
    for (auto &f : files)
        if (f.clu_id == clu_id && f.clu_handle == clu_handle) return &f;
    return nullptr;
}

DLS::File *DLS::find_path(unsigned clu_id, const String &path) {
    for (auto &f : files)
        if (f.clu_id == clu_id && same_path(f.path, path)) return &f;
    return nullptr;
}

bool DLS::has_listing(unsigned clu_id, unsigned clu_handle) {
    for (auto &l : lists)
        if (l.clu_id == clu_id && l.clu_handle == clu_handle) return true;
    return false;
}

DLS::Seg *DLS::seg_at(File &f, unsigned index) {
    unsigned lo = 0;
    unsigned hi = static_cast<unsigned>(f.segs.size());

    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2;
        if (f.segs[mid]->index == index) return f.segs[mid];
        if (f.segs[mid]->index < index) lo = mid + 1;
        else hi = mid;
    }

    return nullptr;
}

DLS::Seg *DLS::seg_fill(File &f, unsigned index, Cluster *d, unsigned handle) {
    Seg *s = seg_at(f, index);

    if (!s) {
        s = new Seg{};
        s->index = index;

        unsigned pos = static_cast<unsigned>(f.segs.size());
        while (pos && f.segs[pos - 1]->index > index) --pos;

        f.segs.append(s);
        for (unsigned i = static_cast<unsigned>(f.segs.size()) - 1; i > pos; --i)
            f.segs[i] = f.segs[i - 1];
        f.segs[pos] = s;
    }

    if (s->eof || s->len >= seg_bytes) return s;

    const unsigned got = d->read(
        s->data + s->len,
        handle,
        index * seg_bytes + s->len,
        seg_bytes - s->len
    );

    if (got == (unsigned)-1) return nullptr;
    if (got == 0) s->eof = true;
    else s->len += got;

    return s;
}

bool DLS::write_back(Cluster *d, File &f) {
    bool ok = true;

    for (auto *s : f.segs) {
        if (!s->dirty) continue;

        if (d->write(s->data, f.clu_handle, s->index * seg_bytes, s->len) == (unsigned)-1) ok = false;
        else s->dirty = false;
    }

    return ok;
}

void DLS::free_segs(File &f) {
    while (f.segs.size()) {
        delete f.segs[f.segs.size() - 1];
        f.segs.remove(f.segs.size() - 1);
    }
}

void DLS::release(Cluster *d, File &f) {
    if (d) d->close(f.clu_handle);
    free_segs(f);

    for (auto &l : lists)
        if (l.clu_id == f.clu_id && l.clu_handle == f.clu_handle) {
            lists.remove(&l);
            break;
        }

    files.remove(&f);
}

void DLS::evict_idle() {
    if (files.size() < cache_cap) return;

    File *best = nullptr;

    for (auto &f : files) {
        if (f.refs) continue;
        if (f.segs.size()) continue;
        if (!best || f.stamp < best->stamp) best = &f;
    }

    if (!best)
    for (auto &f : files) {
        if (f.refs) continue;
        if (!best || f.stamp < best->stamp) best = &f;
    }

    if (best) release(search_disk(best->clu_id), *best);
}

bool DLS::acquire(Cluster *d, unsigned clu_id, const String &path, unsigned &handle) {
    if (auto *f = find_path(clu_id, path)) {
        ++f->refs;
        f->stamp = ++stamp_counter;
        handle = f->clu_handle;
        return true;
    }

    evict_idle();

    const unsigned h = d->open(String{path});
    if (h > (unsigned)-64) { handle = h; return false; }

    files.append(File{clu_id, h, String{path}, 1, ++stamp_counter, {}});

    handle = h;
    return true;
}

void DLS::clear_lists() {
    lists.clear();
}

void DLS::invalidate(Cluster *d, unsigned clu_id, const String &path) {
    clear_lists();

    File *f = find_path(clu_id, path);
    if (!f) return;
    if (f->refs) return;

    if (d) write_back(d, *f);
    release(d, *f);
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
            unsigned handle = 0;
            if (!acquire(driver, id, path_part[1], handle)) return handle;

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

    const unsigned cid = win->clu_id;
    const unsigned handle = win->clu_handle;

    win->clu_handle = 0;

    File *f = find_handle(cid, handle);
    if (f && f->refs) --f->refs;

    return 0;
}

unsigned DLS::read(void *buf, CDMHandle *h, unsigned byte_offset, unsigned byte_read){
    if (!h) return (unsigned)-1;

    Cluster *d = search_disk(h);
    if (!d) return (unsigned)-1;

    File *f = find_handle(h->clu_id, h->clu_handle);
    if (!f) return (unsigned)-1;
    if (!byte_read) return 0;

    u8 *dst = static_cast<u8 *>(buf);
    unsigned done = 0;

    while (done < byte_read) {
        const unsigned at = byte_offset + done;
        const unsigned index = at / seg_bytes;
        const unsigned in = at % seg_bytes;

        unsigned piece = seg_bytes - in;
        if (piece > byte_read - done) piece = byte_read - done;

        Seg *s = seg_fill(*f, index, d, h->clu_handle);
        if (!s) break;

        unsigned avail = (s->len > in) ? (s->len - in) : 0;
        if (avail > piece) avail = piece;

        __builtin_memcpy(dst + done, s->data + in, avail);
        done += avail;

        if (avail < piece) break;
    }

    return done;
}

unsigned DLS::write(void *buf, CDMHandle *h, unsigned byte_offset, unsigned byte_write){
    if (!h) return (unsigned)-1;

    Cluster *d = search_disk(h);
    if (!d) return (unsigned)-1;

    File *f = find_handle(h->clu_id, h->clu_handle);
    if (!f) return (unsigned)-1;
    if (!byte_write) return 0;

    const u8 *src = static_cast<const u8 *>(buf);
    unsigned done = 0;

    while (done < byte_write) {
        const unsigned at = byte_offset + done;
        const unsigned index = at / seg_bytes;
        const unsigned in = at % seg_bytes;

        unsigned piece = seg_bytes - in;
        if (piece > byte_write - done) piece = byte_write - done;

        Seg *s = seg_at(*f, index);

        if (s) {
            __builtin_memcpy(s->data + in, src + done, piece);
            if (s->len < in + piece) s->len = in + piece;
            s->dirty = true;
            s->eof = false;
            done += piece;
            continue;
        }

        const unsigned put = d->write(
            const_cast<u8 *>(src + done),
            h->clu_handle,
            at,
            piece
        );

        if (put == (unsigned)-1 || put == 0) break;
        done += put;
        if (put < piece) break;
    }

    if (done) clear_lists();

    return done;
}

const Cluster::EntryList *DLS::list(CDMHandle *h){
    if (!h) return nullptr;

    Cluster *d = search_disk(h);
    if (!d) return nullptr;

    for (auto &l : lists)
        if (l.clu_id == h->clu_id && l.clu_handle == h->clu_handle) return &l.entries;

    if (!find_handle(h->clu_id, h->clu_handle)) return nullptr;

    Cluster::EntryList probe;
    const unsigned need = d->list(h->clu_handle, probe);
    if (need == (unsigned)-1) return nullptr;

    Listing *l = lists.space_append();
    new (l) Listing{h->clu_id, h->clu_handle, Cluster::EntryList{need}};

    if (d->list(h->clu_handle, l->entries) == (unsigned)-1) {
        lists.remove(l);
        return nullptr;
    }

    return &l->entries;
}

size_t DLS::drop(size_t bytes_num){
    size_t done = 0;

    for (auto &f : files) {
        if (done >= bytes_num) break;

        Cluster *d = search_disk(f.clu_id);

        while (f.segs.size() && done < bytes_num) {
            Seg *s = f.segs[0];

            if (s->dirty) {
                if (!d || d->write(s->data, f.clu_handle, s->index * seg_bytes, s->len) == (unsigned)-1) break;
            }

            done += s->len;
            delete s;
            f.segs.remove(size_t{0});
        }
    }

    rtl::array<File *> closed;

    for (auto &f : files)
        if (!f.refs && !f.segs.size() && !has_listing(f.clu_id, f.clu_handle)) closed.append(&f);

    for (auto *f : closed) release(search_disk(f->clu_id), *f);

    return done;
}

unsigned DLS::create(CDMHandle *h, String s){
    if (!h) return (unsigned)-1;
    if (auto d = search_disk(h);d) {
        const unsigned re = d->create(s);
        if (!re) invalidate(d, h->clu_id, s);
        return re;
    }
    else return (unsigned)-1;
}

unsigned DLS::del(CDMHandle *h, String s){
    if (!h) return (unsigned)-1;
    if (auto d = search_disk(h);d) {
        invalidate(d, h->clu_id, s);
        return d->delet(s);
    }
    else return (unsigned)-1;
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

Cluster *DLS::search_disk(unsigned cid) {
    for (auto [driver, id, letter] : space)
    if (cid == id)
    return driver;
    return nullptr;
}
