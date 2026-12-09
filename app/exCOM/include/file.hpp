#ifndef __app_include_file_hpp
#define __app_include_file_hpp

namespace redos {

class file {
public:
    file() = default;
    ~file();

    file(const file &) = delete;
    file &operator = (const file &) = delete;

    bool open(const char *path);
    void close();

    bool valid() const;
    explicit operator bool () const;
    unsigned handle() const;

    int read(void *buf, unsigned byte_offset, unsigned count) const;
    int operator [] (unsigned index) const;
    int write(const void *buf, unsigned byte_offset, unsigned count) const;
    int list(void *buf, unsigned bytes) const;

    /** Self entry from list(): file size and raw attribute. */
    bool stat(unsigned &size, unsigned &attr) const;

private:
    unsigned handle_ = 0;
};

}

#endif
