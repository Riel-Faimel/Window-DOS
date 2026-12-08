#ifndef __include_interface_exec_TCB_hpp
#define __include_interface_exec_TCB_hpp

#include <global/type.hpp>

/**
 * What a TCB frame push means.  The concrete TCB maps this to its own
 * architectural frame, so the scheduler never has to know where xflag/xip
 * live.
 */
enum class TCBField : u8 {
    flags,
    ip,
    word,
};

/**
 * Generic thread control block.
 *
 * TCB itself owns only TCB-local operations.  CPU context switching, idle
 * and destruction are ArchContext operations.
 */
class TCB {
public:
    virtual void tcb_push(TCBField field, size_t value = 0) = 0;
    virtual void tcb_set_ip(size_t ip) = 0;

    TCB *next = nullptr;
    TCB *prev = nullptr;
    u16 time_size = 1;
    u16 remain_size = 1;
    size_t int_handler = 0;
    size_t wait_handler = 0;
    struct PCB *pcb = nullptr;

    // thread::cut 的延迟投递：先由 handle_trap 保存上下文，
    // 再在调度前对 cut_tid 执行真正的 scheduler::cut。
    TCB *cut_tid = nullptr;
    size_t cut_num = 0;
    void *cut_argv = nullptr;

    TCB(const TCB &) = delete;
    TCB &operator=(const TCB &) = delete;

protected:
    TCB() = default;
    ~TCB() = default;   // non-virtual: destruction goes through ArchContext
};

static_assert(sizeof(TCB) == 40);

#pragma GCC diagnostic push
static_assert(__builtin_offsetof(TCB, next) == 4);
static_assert(__builtin_offsetof(TCB, prev) == 8);
static_assert(__builtin_offsetof(TCB, remain_size) == 14);
static_assert(__builtin_offsetof(TCB, int_handler) == 16);
static_assert(__builtin_offsetof(TCB, wait_handler) == 20);
static_assert(__builtin_offsetof(TCB, pcb) == 24);
static_assert(__builtin_offsetof(TCB, cut_tid) == 28);
static_assert(__builtin_offsetof(TCB, cut_num) == 32);
static_assert(__builtin_offsetof(TCB, cut_argv) == 36);
#pragma GCC diagnostic pop

#endif
