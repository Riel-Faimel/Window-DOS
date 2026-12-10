#ifndef __app_include_line_hpp
#define __app_include_line_hpp

#include "pipe.hpp"

namespace redos {

void read_line(pipe &kbd, char *buf, unsigned cap);

}

#endif
