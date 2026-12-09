#include "_geh.hpp"

void GlobalExceptionHandler::terminate(
    GlobalExceptionType type, 
    __cxa_exception */*head*/, 
    void *//exception
) {
    switch (type) {
    case GlobalExceptionType::UnwindBreak: {
        kout << "[GEH] <Unwind Fault>\n";
    } break;
    default: {
        ;
    } break;
    }
    thread::exit();
}

void terminate(__cxa_exception *head, void *exception) {
    // 异常对象本身就是一个 const char*，要解一层才是那串字；
    // 以前直接把对象的字节当字符串打，屏幕上只有一两个乱码字符。
    if (head->exceptionType == (void *)&typeid(const char *))
        kout << *static_cast<const char *const *>(exception);
    else
        kout << *static_cast<u32 *>(exception);
    kout << '\n';
    geh.terminate(GlobalExceptionType::UnwindBreak, head, exception);
}