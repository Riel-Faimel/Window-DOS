//#define LocalDebug
#include "syscall.hpp"
#include <mm/mm.hpp>
#include <SrvDevMgr/SM.hpp>
#include "work.hpp"
#include <interface/exec/PCB.hpp>
#include <HL/list>
#include <HL/queue>
#include <thread>
#include <mdk/manager>

SYSCALL_ENTRY(renewDOSsyscall, 0x2f, renewDOS_entry, NativeEax)

#define RE_WORKER_STUB(name)                                                \
    __attribute__((naked, used)) static void name##_stub() {                \
        asm volatile (                                                      \
            "popl %%eax\n"                                                  \
            "popl %%ecx\n"                                                  \
            "pushl %%eax\n"                                                 \
            "call " #name "_work\n"                                         \
            "addl $4, %%esp\n"                                              \
            "movl (%%esp), %%eax\n"                                         \
            "addl $8, %%esp\n"                                              \
            "jmp *%%eax\n"                                                  \
            ::: "memory");                                                  \
    }

RE_WORKER_STUB(print)
RE_WORKER_STUB(run_thread)
RE_WORKER_STUB(stream_open)
RE_WORKER_STUB(cluster_open)
RE_WORKER_STUB(cluster_read)
RE_WORKER_STUB(stream_close)
RE_WORKER_STUB(cluster_close)
RE_WORKER_STUB(cluster_write)
RE_WORKER_STUB(cluster_list)
RE_WORKER_STUB(cluster_create)
RE_WORKER_STUB(cluster_delete)
RE_WORKER_STUB(exec)
RE_WORKER_STUB(wait)
RE_WORKER_STUB(alloc)
RE_WORKER_STUB(free)
RE_WORKER_STUB(stream_read_plain)
RE_WORKER_STUB(screen_open)
RE_WORKER_STUB(screen_info)
RE_WORKER_STUB(screen_flush)
RE_WORKER_STUB(screen_wait)
RE_WORKER_STUB(screen_close)

// read worker 同时跑两类投递：缺省 tag = 0 是 syscall 调用对象，
// tag = 1 是 IntStream 投递过来的数据事件。
extern "C" __attribute__((naked)) void stream_read_stub() {
    asm volatile (
        "popl %%eax\n"
        "popl %%ecx\n"
        "pushl %%ecx\n"
        "pushl %%eax\n"
        "call stream_read_pump\n"
        "addl $8, %%esp\n"
        "movl (%%esp), %%eax\n"
        "addl $8, %%esp\n"
        "jmp *%%eax\n"
        ::: "memory");
}

void renewDOSsyscall::loop(size_t, void *) {
    while(1) thread::rest();
}

void renewDOSsyscall::handle(SyscallArgs &args) {
    LocalDebugInfo(kout << "[n" << (int)args.number << "]";)
    size_t self = 0;
    asm volatile ("movl %%fs:8, %0" : "=r"(self));
    auto *x86 = static_cast<arch::X86TCB *>(reinterpret_cast<TCB *>(self));
    TCB *caller = reinterpret_cast<TCB *>(self);

    switch (args.number) {
    case syscall::re::print: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&print_stub);
        }
        auto *c = new PrintCall{
            reinterpret_cast<const char *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::run_thread: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&run_thread_stub);
        }
        auto *c = new RunThreadCall{
            reinterpret_cast<void (*)(size_t, void *)>(args.arg0),
            args.arg1,
            reinterpret_cast<void *>(args.arg2),
            args.arg3,
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::stream_open: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&stream_open_stub);
        }
        auto *c = new StreamOpenCall{
            reinterpret_cast<const char *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::stream_read_block: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&stream_read_stub);
        }
        auto *c = new StreamReadCall{
            reinterpret_cast<SDMHandle *>(args.arg0),
            reinterpret_cast<void *>(args.arg1),
            static_cast<unsigned>(args.arg2),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_open: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_open_stub);
        }
        auto *c = new ClusterOpenCall{
            reinterpret_cast<const char *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_read: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_read_stub);
        }
        auto *c = new ClusterReadCall{
            reinterpret_cast<CDMHandle *>(args.arg0),
            reinterpret_cast<void *>(args.arg1),
            static_cast<unsigned>(args.arg2),
            static_cast<unsigned>(args.arg3),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::stream_close: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&stream_close_stub);
        }
        auto *c = new StreamCloseCall{
            reinterpret_cast<SDMHandle *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_close: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_close_stub);
        }
        auto *c = new ClusterCloseCall{
            reinterpret_cast<CDMHandle *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_write: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_write_stub);
        }
        auto *c = new ClusterWriteCall{
            reinterpret_cast<CDMHandle *>(args.arg0),
            reinterpret_cast<void *>(args.arg1),
            static_cast<unsigned>(args.arg2),
            static_cast<unsigned>(args.arg3),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_list: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_list_stub);
        }
        auto *c = new ClusterListCall{
            reinterpret_cast<CDMHandle *>(args.arg0),
            reinterpret_cast<char *>(args.arg1),
            static_cast<unsigned>(args.arg2),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_create: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_create_stub);
        }
        auto *c = new ClusterCreateCall{
            reinterpret_cast<const char *>(args.arg0),
            static_cast<u32>(args.arg1),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::cluster_delete: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&cluster_delete_stub);
        }
        auto *c = new ClusterDeleteCall{
            reinterpret_cast<const char *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::exec: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&exec_stub);
        }
        auto *c = new ExecCall{
            reinterpret_cast<const char *>(args.arg0),
            args.arg1,
            reinterpret_cast<void *>(args.arg2),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::wait: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&wait_stub);
        }
        auto *c = new WaitCall{
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::alloc: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&alloc_stub);
        }
        auto *c = new AllocCall{
            args.arg0,
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::free: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&free_stub);
        }
        auto *c = new FreeCall{
            reinterpret_cast<void *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::stream_read_plain: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&stream_read_plain_stub);
        }
        auto *c = new StreamReadPlainCall{
            reinterpret_cast<SDMHandle *>(args.arg0),
            reinterpret_cast<void *>(args.arg1),
            static_cast<unsigned>(args.arg2),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::screen_open: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&screen_open_stub);
        }
        auto *c = new ScreenOpenCall{
            reinterpret_cast<const char *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::screen_info: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&screen_info_stub);
        }
        auto *c = new ScreenInfoCall{
            reinterpret_cast<ScreenHandle *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::screen_flush: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&screen_flush_stub);
        }
        const unsigned xy = static_cast<unsigned>(args.arg2);
        const unsigned wh = static_cast<unsigned>(args.arg3);
        auto *c = new ScreenFlushCall{
            reinterpret_cast<ScreenHandle *>(args.arg0),
            reinterpret_cast<const u8 *>(args.arg1),
            xy >> 16, xy & 0xFFFFu,
            wh >> 16, wh & 0xFFFFu,
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::screen_wait: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&screen_wait_stub);
        }
        auto *c = new ScreenWaitCall{
            reinterpret_cast<ScreenHandle *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::screen_close: {
        static TCB *worker = nullptr;
        if (!worker) {
            worker = Multi_Channel_executor.run(loop, 0, nullptr, {}, 1, 0);
            if (!worker) return;
            Multi_Channel_executor.reg_int(0, worker, (void *)&screen_close_stub);
        }
        auto *c = new ScreenCloseCall{
            reinterpret_cast<ScreenHandle *>(args.arg0),
            x86->frame.context.xax, x86->frame.xflag, caller
        };
        Multi_Channel_executor.cut(0, worker, 0, c);
    } break;
    case syscall::re::stream_read_int: {
        // 中断流的读：入口占位，暂不实现。
    } break;
    default: {
        return;
    } break;
    }
}
