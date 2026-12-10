#ifndef __app_include_out_hpp
#define __app_include_out_hpp

namespace redos {

class text;

struct hex {
    unsigned value;
    unsigned digits;
};

class out {
    static constexpr unsigned buffer_size = 256;
    char buffer[buffer_size];
    unsigned used = 0;
    text *text_backend = nullptr;

    void push(char c);
    void number(unsigned value, unsigned base, unsigned digits);

public:
    out() = default;
    ~out();

    /** 立即把缓冲区内容交给内核。换行和缓冲区满时自动调用。 */
    void flush();

    /** 不为空时输出到 screen 文字终端；传 nullptr 恢复控制台。 */
    void set_text(text *t);

    out &operator << (const char *s);
    out &operator << (char c);

    out &operator << (unsigned v);
    out &operator << (int v);

    out &operator << (hex h);
    out &operator << (const void *p);
};

extern out cout;

}

#endif
