#ifndef __include_global_init_hpp
#define __include_global_init_hpp

// Global constructor tiers.  A smaller value is constructed earlier.
// start.cpp walks the .ctors table forwards, and mkcfg/x86/x86.ld places
// the .ctors.NNNNN sections so that this order is the run order.
// Anything without an InitPriority attribute lands in the plain .ctors
// block and is constructed last, in link order.
namespace init_order {
enum tier : unsigned {
    screen    = 101,
    serial    = 102,
    stream    = 103,
    paging    = 104,
    arch      = 105,
    interrupt = 106,
    physical  = 107,
    memory    = 108,
    heap      = 109,
};
}

#define InitPriority(t) __attribute__((init_priority(t)))

#endif
