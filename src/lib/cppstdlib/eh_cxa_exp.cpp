#pragma GCC optimize("Os")

#include "eh_frame.hpp"
#include <cxx/exception.hpp>
#include <exception>
#include <global/new.hpp>
#include <mm/krnlheap.hpp>

void *eh_thrown_type = nullptr;

namespace {
ExceptionPool *eh_exception_pool = nullptr;
} // namespace 

ExceptionPool::ExceptionPool() noexcept:
base_{static_cast<u8 *>(heap->alloc(size_))}, used_{0} { eh_exception_pool = this; }

void *ExceptionPool::alloc(size_t object_size, size_t header_size) noexcept {
    if (!base_) return nullptr;

    constexpr size_t align = 16u;
    u8 *start = base_ + used_;
    u8 *object = reinterpret_cast<u8 *>(
        (reinterpret_cast<size_t>(start + header_size) + align - 1)
        & ~(align - 1)
    );
    const size_t need = static_cast<size_t>(object - start) + object_size;

    if (need > size_ - used_) return nullptr;

    used_ += need;
    return object;
}

void ExceptionPool::free(void *) noexcept {
    // Bump pool: individual slots are intentionally not reclaimed.
}

extern "C" {

__attribute__((used))
void *__cxa_allocate_exception(size_t size) noexcept {
    return eh_exception_pool
        ? eh_exception_pool->alloc(size, sizeof(__cxa_exception))
        : nullptr;
}

__attribute__((used))
void __cxa_free_exception(void *ptr) noexcept {
    if (eh_exception_pool) eh_exception_pool->free(ptr);
}

__attribute__((used, noreturn))
void eh_frame_tranveser(__cxa_exception *header, void *obj) {
    EhContext ctx;
    eh_capture(&ctx);

    EhContext probe = ctx;
    for (u32 i = 0; i < 64; ++i) {
        u32 pc = probe.eip - 1;

        u32 lsda = 0;
        u32 func = 0;
        if (eh_lookup(pc, lsda, func) && lsda) {
            u32 landing = 0;
            u32 selector = 0;
            s32 offset = 0;
            void *type = header
                ? const_cast<void *>(header->exceptionType)
                : eh_thrown_type;
            if (eh_lsda_match((const u8 *)lsda, func, pc, type,
                              landing, selector, offset)) {
                eh_landing = landing;
                eh_exc = (u32)obj + offset;
                eh_sel = selector;
                eh_install(&probe);
            }
        }

        if (!eh_unwind_step(probe)) break;
    }

    // 展开失败（走到没有 FDE 的栈顶）：交给异常自己的 terminate_handler
    if (header && header->terminateHandler)
        header->terminateHandler(
            GlobalExceptionType::UnwindBreak, header, obj
        );
    while(1);
}

__attribute__((used, noreturn))
void __cxa_throw(void * thrown_exception, void * tinfo, void (*dest) (void *)) {
    __cxa_exception *header = ((__cxa_exception *) thrown_exception - 1);
    eh_thrown_type = tinfo;
    header->exceptionType = tinfo;
    header->exceptionDestructor = dest;
    header->terminateHandler = terminate;
    eh_frame_tranveser(header, thrown_exception);
}

__attribute__((used))
void *__cxa_begin_catch (void *exc) noexcept {
    return exc;
}
__attribute__((used))
void __cxa_end_catch () noexcept {}

__attribute__((used))
void __gxx_personality_v0() {}

__attribute__((used))
void _Unwind_Resume() {}

[[noreturn]]
void __cxa_throw_bad_array_new_length() { __builtin_unreachable(); }

}

namespace std {

bad_cast::~bad_cast() {}
bad_typeid::~bad_typeid() {}

} // namespace std

extern "C" [[noreturn]] void __cxa_bad_cast() {
    void *mem = __cxa_allocate_exception(sizeof(std::bad_cast));
    std::bad_cast *e = new (mem) std::bad_cast();
    __cxa_throw(e, (void *)&typeid(std::bad_cast), nullptr);
}

extern "C" [[noreturn]] void __cxa_bad_typeid() {
    void *mem = __cxa_allocate_exception(sizeof(std::bad_typeid));
    std::bad_typeid *e = new (mem) std::bad_typeid();
    __cxa_throw(e, (void *)&typeid(std::bad_typeid), nullptr);
}
