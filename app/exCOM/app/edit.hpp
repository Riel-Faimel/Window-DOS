#ifndef __app_edit_hpp
#define __app_edit_hpp

#include "file.hpp"
#include "pipe.hpp"

void edit_file(redos::file &f, redos::pipe &kbd, const char *path, unsigned size, bool hex);

#endif
