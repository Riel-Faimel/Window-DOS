#ifndef __include_global_new_hpp
#define __include_global_new_hpp

#include <global/type.hpp>

/**
 * 分配接口。
 *
 * operator new(size_t) 不加对齐（走 heap 的 8 字节 size class，最省空间）；
 * 需要更强对齐的类型（扩展对齐，如 alignas(64)）由下面带 std::align_val_t
 * 的重载处理，编译器会按类型自动选择。
 *
 * 这里不包含 <new>：它把标准释放函数声明成 noexcept，与下面这些 freestanding
 * 定义冲突。std::align_val_t 直接声明即可——Itanium ABI 按名字修饰，
 * 与 <new> 里的是同一个符号。
 */
namespace std {
    enum class align_val_t : size_t;
}

void *operator new(size_t);
void *operator new[](size_t);
inline void *operator new(size_t, void *ptr) { return ptr; }

// 扩展对齐分配
void *operator new(size_t, std::align_val_t);
void *operator new[](size_t, std::align_val_t);

void operator delete(void *);
void operator delete(void *, unsigned);
void operator delete[](void *);
void operator delete[](void *, unsigned);

// 扩展对齐释放（含 sized 形式，编译器可能选任一个）
void operator delete(void *, std::align_val_t);
void operator delete[](void *, std::align_val_t);
void operator delete(void *, size_t, std::align_val_t);
void operator delete[](void *, size_t, std::align_val_t);

#endif
