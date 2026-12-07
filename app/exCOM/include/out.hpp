#ifndef __app_include_out_hpp
#define __app_include_out_hpp

namespace redos {

struct hex {
    unsigned value;
    unsigned digits;
};

class out {
public:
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
