#pragma once

#include <global/type.hpp>

enum class GlobalExceptionType : u32 {
BadMemoryAlloc,
InvalidTCB,

UnwindBreak,
};

extern "C" {

struct __cxa_exception {
    using terminate_handler = void (*)(GlobalExceptionType, __cxa_exception *, void *);

    const void *exceptionType;
    void (*exceptionDestructor) (void *);
    terminate_handler	terminateHandler;
    __cxa_exception *	nextException;

    int	handlerCount;
    int	handlerSwitchValue;
    const char *actionRecord;
    const char *languageSpecificData;
    void *catchTemp;
    void *adjustedPtr;
};

void terminate(GlobalExceptionType, struct __cxa_exception *, void *);

}