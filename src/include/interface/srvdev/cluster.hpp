#ifndef __include_interface_srvdev_cluster_hpp
#define __include_interface_srvdev_cluster_hpp

#include <global/type.hpp>
#include <string>
#include <HL/static_array>

class Cluster {
public:
    enum class FileKind : u8 {
        file      = 0,
        directory = 1,
    };

    struct entry {
        String name;
        size_t size;
        FileKind kind;
        /**
         * TODO:
         * filled here for more information
         */
    };

    virtual ~Cluster() = default;
    virtual unsigned create(String) = 0;
    virtual unsigned delet(String) = 0;

    virtual unsigned open(String) = 0;
    virtual unsigned close(unsigned) = 0;

    virtual unsigned read(void *, unsigned, unsigned, unsigned) = 0;
    virtual unsigned write(void *, unsigned, unsigned, unsigned) = 0;

    /**
     * for dir, list all file and attribute
     * for file, list itself name and attribute
     */
    using EntryList = rtl::static_array<entry, 64>;
    virtual unsigned list(unsigned, EntryList &) = 0;

    virtual void *mmap(unsigned, void *) = 0;
    virtual unsigned cmd(unsigned, String, void *argv, unsigned argc) = 0;
};

#endif
