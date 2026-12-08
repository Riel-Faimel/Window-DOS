#ifndef __app_include_pipe_hpp
#define __app_include_pipe_hpp

namespace redos {

class pipe {
public:
    pipe() = default;
    ~pipe();

    pipe(const pipe &) = delete;
    pipe &operator = (const pipe &) = delete;

    bool open(const char *name);
    void close();

    bool valid() const;
    explicit operator bool () const;
    unsigned handle() const;

    int read(void *buf, unsigned count);
    int read_plain(void *buf, unsigned count);
    pipe &operator >> (char &c);
    pipe &operator >> (unsigned char &c);

private:
    unsigned handle_ = 0;
};

}

#endif
