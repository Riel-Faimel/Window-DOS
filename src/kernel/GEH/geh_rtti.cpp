#include "_geh.hpp"

void GlobalExceptionHandler::terminate(GlobalExceptionType type, __cxa_exception *head, void *exception) {
    (void *)head;
    (void *)exception;
    switch (type) {
    case GlobalExceptionType::UnwindBreak: {
        kout << "[GEH] <Unwind Fault>\n";
    } break;
    default: {
        ;
    } break;
    }
}

void terminate(__cxa_exception *head, void *exception) {
    if (head->exceptionType == (void *)&typeid(const char *))
    kout << static_cast<const char *>(exception);
    else
    kout << *static_cast<u32 *>(exception);
    kout << '\n';
    geh.terminate(GlobalExceptionType::UnwindBreak, head, exception);
}