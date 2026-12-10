// Demo for basiclib: allocate 64 bytes, free them, report success.
// Build: cc B:\TEST\DEMO.C B:\TEST\DEMO.EXE   (copy basic.h to B:\INCLUDE)

#include "basic.h"

int main() {
    char *p = sys_alloc(64);

    if (p == 0) return 0;

    sys_free(p);
    return 1;
}
