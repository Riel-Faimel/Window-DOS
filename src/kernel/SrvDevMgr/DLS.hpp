#ifndef __kernel_CDM_DLS_hpp
#define __kernel_CDM_DLS_hpp

/**
 * DLS (Driver Letter Space) is a space for all cluster service device
 * it is manage and give call to cluster service device
 */

#include <global/type.hpp>
#include <interface/srvdev/cluster.hpp>
#include <interface/wm/wh.hpp>
#include <HL/container>
#include <string>
#include <PDS/pds.hpp>

class DLS {
    struct DriveInfo{
        Cluster *driver;
        unsigned cid;
        /**
         * also partition manager or file system
         */
        String driver_letter;
    };
    rtl::array<DriveInfo> space;

    /**
     * skip A:
     * B: for boot disk
     */
    unsigned did_count = 1;

    static constexpr unsigned seg_bytes = 1024;
    static constexpr unsigned cache_cap = 16;

    struct Seg {
        unsigned index;
        unsigned len;
        bool eof;
        bool dirty;
        u8 data[seg_bytes];
    };

    struct File {
        unsigned clu_id;
        unsigned clu_handle;
        String path;
        unsigned refs;
        unsigned stamp;
        rtl::array<Seg *> segs;
    };

    struct Listing {
        unsigned clu_id;
        unsigned clu_handle;
        Cluster::EntryList entries;
    };

    rtl::list<File> files;
    rtl::list<Listing> lists;
    unsigned stamp_counter = 0;

    File *find_handle(unsigned, unsigned);
    File *find_path(unsigned, const String &);
    bool has_listing(unsigned, unsigned);
    Seg *seg_at(File &, unsigned);
    Seg *seg_fill(File &, unsigned, Cluster *, unsigned);
    bool write_back(Cluster *, File &);
    void free_segs(File &);
    void release(Cluster *, File &);
    void evict_idle();
    bool acquire(Cluster *, unsigned, const String &, unsigned &);
    void invalidate(Cluster *, unsigned, const String &);
    void clear_lists();

public:
    DLS() noexcept = default;
    /**
     * regist an FS mode
     * called by FS mode in initial function
     */
    void regist(Cluster *, String = String{});

    /**
     * read/write(Window, begin byte, byte nums) for read by sectors
     */
    unsigned read(void *, CDMHandle *, unsigned, unsigned);
    unsigned write(void *, CDMHandle *, unsigned, unsigned);
    /**
     * start(Window, String "A:") for open a device only
     * open(Window, String "A:\") for open a device also path on it
     */
    unsigned open(CDMHandle *, String);
    unsigned close(CDMHandle *);
    /**
     * creat/del(Window, String path) for files or folders, 
     * folder as file in this way
     */
    unsigned create(CDMHandle *, String, u32 attr = 0);
    unsigned del(CDMHandle *, String);
    const Cluster::EntryList *list(CDMHandle *);
    unsigned control(CDMHandle *, unsigned, String, void *argv, unsigned argc);
    /**
     * mmap(Window, String) for map handling object to memory
     */
    void *mmap(CDMHandle *, void *);
    /**
     * drop(bytes_num) write back and discard cached file content
     * until bytes_num bytes are dropped, return the bytes really dropped
     */
    size_t drop(size_t bytes_num);

    const rtl::array<DriveInfo> &info() const { return space; }
private:
    Cluster *search_disk(CDMHandle *);
    Cluster *search_disk(unsigned);
    rtl::pair<CDMHandle *, unsigned> start_disk(String);
};

extern DLS driverletterspace;

#endif
