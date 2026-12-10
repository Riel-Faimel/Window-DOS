#ifndef __cc_exmz_hpp
#define __cc_exmz_hpp

#include "diagnostics.hpp"

namespace cc {

class ExmzImage {
public:
    static void build_header(unsigned char header[64], unsigned image_size,
                             unsigned bss_size);

    static bool write(const char* path, const unsigned char* image,
                      unsigned image_size, unsigned bss_size,
                      Diagnostics& diag);
};

}

#endif
