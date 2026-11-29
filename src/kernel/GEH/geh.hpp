#ifndef __kernel_GEH_geh_hpp
#define __kernel_GEH_geh_hpp

#include <cxx/exception.hpp>

namespace {

class GlobalExceptionHandler {
public:
    GlobalExceptionHandler() = default;
    void terminate(GlobalExceptionType, __cxa_exception *, void *);
};
GlobalExceptionHandler geh;

};

#endif