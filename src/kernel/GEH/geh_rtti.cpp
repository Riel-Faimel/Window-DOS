#include "_geh.hpp"
#include <typeinfo>

void GlobalExceptionHandler::terminate(GlobalExceptionType type, __cxa_exception *head, void *exception) {
    switch (type) {
    case GlobalExceptionType::UnwindBreak: {
        kout << "[GEH] <Unwind Fault>\n";
    } break;
    case GlobalExceptionType::BadMemoryAlloc: {
        ;
    } break;
    default: {
        ;
    } break;
    }
    BasicShell shell;
    asm volatile ("sti");
    shell.main();
}

void terminate(GlobalExceptionType type, __cxa_exception *head, void *exception) {
    if (head->exceptionType == (void *)&typeid(const char *))
    kout << static_cast<const char *>(exception);
    else 
    kout << *static_cast<u32 *>(exception);
    kout << '\n';
    geh.terminate(type, head, exception);
}