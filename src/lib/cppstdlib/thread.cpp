#include <thread>

extern "C" {

[[noreturn]] void _Sexit();
void _Srest();
void _Scut();

}

namespace thread {
    
[[noreturn]] void exit() {
    _Sexit();
};

void rest() {
    _Srest();
}

/**
 * 延迟 cut：先把目标挂到当前 TCB 上，再保存上下文。
 * 真正的 scheduler::cut 由 handle_trap 在 keep_context 之后、调度之前执行，
 * 这样目标（包括当前线程自己）一定已经处于已保存状态。
 */
void cut(TCB *tid, size_t num, void *argv) {
    size_t self = 0;
    asm volatile ("movl %%fs:8, %0" : "=r"(self));

    auto *tcb = reinterpret_cast<TCB *>(self);
    if (!tcb || !tid) return;

    tcb->cut_tid = tid;
    tcb->cut_num = num;
    tcb->cut_argv = argv;
    _Scut();
}

} // namespace thread 