#include "ps2.hpp"
#include <port>
#include <stdio>
#include <global/macro.hpp>
#include <id/id.hpp>
#include <interface/hardev/drvhead.hpp>
#include <interface/knlobj/knlobj.hpp>
#include <interface/srvdev/stream.hpp>
#include <multiCE/Multi-Channel_exec.hpp>
#include "ps2_c.h"

#define DATA 0x60
#define CMD 0x64

class PS2_KB : public SerialPort {
    ps2 &drv;
    bool left_shift = false;
    bool right_shift = false;
    bool ctrl = false;
    bool alt = false;
    bool caps = false;
    bool extended = false;
    u8 skip = 0;
public:
    PS2_KB(ps2 &drv_): drv{drv_} {}

    unsigned take(void *, unsigned, unsigned) override;
    unsigned give(void *, unsigned, unsigned) override { return 0; }
};

class PS2_MS : public SerialPort {
    ps2 &drv;
public:
    PS2_MS(ps2 &drv_): drv{drv_} {}

    unsigned take(void *buf, unsigned, unsigned num) override {
        if (!buf) return 0;
        auto out = static_cast<u8 *>(buf);
        unsigned count = 0;
        while (count < num && !drv.mouse_buffer.empty())
            out[count++] = drv.mouse_buffer.pop();
        return count;
    }
    unsigned give(void *, unsigned, unsigned) override { return 0; }
};

/**
 * 键盘的流服务对象：只引用 PS2_KB。
 *
 * 句柄只分配打开者编号（下标 + 1）；数据不走缓冲队列，由 dispatch() 在
 * 事件上下文里解码后，通过 IntEvent 直接投递给登记的等待者。
 */
class KBStream : public IntStream {
    struct Slot {
        bool used = false;
    };

    PS2_KB &kb;
    rtl::array<Slot> slots;
    rtl::list<TCB *> waiters;

public:
    explicit KBStream(PS2_KB &kb_): kb{kb_}, slots{}, waiters{} {}

    // 等待数据的线程：数据到达时由流负责分发唤醒
    void regist(TCB *t) override {
        if (!t) return;

        bool known = false;
        for (auto *w : waiters) if (w == t) { known = true; break; }
        if (!known) waiters.append(t);

        // 接到注册就看一次：有数据立刻投递（刚注册的线程也可能被这次 dispatch 切到）
        dispatch();
    }

    void cancel(TCB *t) override {
        if (!t) return;
        waiters.remove(t);
    }

    // 数据到达：解码一批，把数据 cut 给睡着的读 worker
    void dispatch() {
        bool armed = false;
        for (auto *w : waiters) if (w && w->wait_handler) { armed = true; break; }
        if (!armed) return;     // 没人等，字节留在驱动缓冲里

        u8 tmp[8];
        const unsigned got = kb.take(tmp, 0, sizeof tmp);
        if (!got) return;

        for (auto *w : waiters) {
            if (!w || !w->wait_handler) continue;

            auto *ev = new IntEvent{};
            ev->req = reinterpret_cast<void *>(w->wait_handler);
            ev->len = got;
            for (unsigned i = 0; i < got; ++i) ev->data[i] = tmp[i];
            w->wait_handler = 0;

            Multi_Channel_executor.cut(0, w, 1, ev);
        }
    }

    unsigned open(String) override {
        for (unsigned i = 0; i < slots.size(); ++i) {
            if (!slots[i].used) {
                slots[i].used = true;
                return i + 1;
            }
        }
        slots.append(Slot{});
        slots.back().used = true;
        return slots.size();
    }

    unsigned close(unsigned handle) override {
        if (handle == 0 || handle > slots.size()) return ~0u;
        slots[handle - 1].used = false;
        return 0;
    }

    unsigned control(unsigned, String, void *, unsigned) override { return 0; }
    void status() override {}
};

