#ifndef __include_interface_srvdev_cluster_hpp
#define __include_interface_srvdev_cluster_hpp

#include <global/type.hpp>
#include <String>
#include "device.hpp"
#include <HL/static_array>

class Cluster : public DeviceControl {
public:
    enum Attribute : u32 {
        attr_read_only = 0x01,
        attr_hidden    = 0x02,
        attr_system    = 0x04,
        attr_directory = 0x10,
    };

    struct entry {
        String name;
        size_t size;
        u32 attr;
    };

    virtual ~Cluster() = default;
    virtual unsigned create(String, u32 attr = 0) = 0;
    virtual unsigned delet(String) = 0;

    virtual unsigned open(String) = 0;
    virtual unsigned close(unsigned) = 0;

    virtual unsigned read(void *, unsigned, unsigned, unsigned) = 0;
    virtual unsigned write(void *, unsigned, unsigned, unsigned) = 0;

    /**
     * for dir, list all file and attribute
     * for file, list itself name and attribute
     */
    using EntryList = rtl::static_array<entry>;
    virtual EntryList list(unsigned) = 0;

    virtual void *mmap(unsigned, void *) = 0;

    void status() override {}
};

#endif
