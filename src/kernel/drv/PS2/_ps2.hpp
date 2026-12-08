#include "ps2.hpp"
#include "ps2_c.h"
#include <global/macro.hpp>
#include <interface/hardev/drvhead.hpp>
#include <interface/knlobj/knlobj.hpp>
#include <interface/srvdev/stream.hpp>
#include <thread>
#include <port>
#include <stdio>
#include <id/id.hpp>
#include <multiCE/Multi-Channel_exec.hpp>
#include <SrvDevMgr/SDM.hpp>

#define DATA 0x60
#define CMD 0x64

namespace {

class KBStream;

class PS2_KB : public SerialPort {
    rtl::CyBack<u8, 1024> buffer;
    TCB *worker = nullptr;
    bool left_shift = false;
    bool right_shift = false;
    bool ctrl = false;
    bool alt = false;
    bool caps = false;
    bool extended = false;
    u8 skip = 0;
public:
    PS2_KB() = default;

    void regist(TCB *t) { worker = t; }
    void push(u8 data) { buffer.push(data); }
    void input(u8 data);

    unsigned take(void *, unsigned, unsigned) override;
    unsigned give(void *, unsigned, unsigned) override { return 0; }
};

class PS2_MS : public SerialPort {
    rtl::CyBack<u8, 1024> buffer;
public:
    PS2_MS() = default;

    void input(u8 data) { buffer.push(data); }

    unsigned take(void *buf, unsigned, unsigned num) override {
        if (!buf) return 0;
        auto out = static_cast<u8 *>(buf);
        unsigned count = 0;
        while (count < num && !buffer.empty())
            out[count++] = buffer.pop();
        return count;
    }
    unsigned give(void *, unsigned, unsigned) override { return 0; }
};

class KBStream : public IntStream {
    struct Slot {
        bool used = false;
    };

    PS2_KB &kb;
    TCB *worker = nullptr;
    rtl::array<Slot> slots;
    rtl::list<TCB *> waiters;

public:
    explicit KBStream(PS2_KB &kb_);

    void dispatch(u8 scancode) { kb.push(scancode); dispatch(); }

    void regist(TCB *t) override {
        if (!t) return;

        bool known = false;
        for (auto *w : waiters) if (w == t) { known = true; break; }
        if (!known) waiters.append(t);
        dispatch();
    }

    void cancel(TCB *t) override {
        if (!t) return;
        waiters.remove(t);
    }

    void dispatch() override {
        bool armed = false;
        for (auto *w : waiters) if (w && w->wait_handler) { armed = true; break; }
        if (!armed) return;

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

class PS2KBConv : public Converter {
public:
    MatchDegree touch(KernelObj *obj) override {
        auto ob_p = dynamic_cast<PS2_KB *>(obj);
        if (ob_p) { return MatchDegree::MatchWell; }
        else { return MatchDegree::Unknow; }
    }
    void conv(KernelObj *obj) override {
        auto kb = dynamic_cast<PS2_KB *>(obj);
        if (kb) { sdm->regist(new KBStream{*kb}, String("kbd")); }
    }
};

KBStream *ps2_kbd_stream = nullptr;
void ps2_kbd_loop(size_t, void *) {
    while (1) thread::rest();
}

} // namespace 
