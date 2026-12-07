#ifndef __app_read_hpp
#define __app_read_hpp

#include "file.hpp"
#include "pipe.hpp"
#include "out.hpp"

void read_file(redos::file &f, redos::pipe &kbd, bool hex);

#endif
