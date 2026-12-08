#include "ps2.hpp"
#include "ps2_c.h"
#include <global/macro.hpp>
#include <interface/hardev/drvhead.hpp>
#include <interface/knlobj/knlobj.hpp>
#include <interface/srvdev/stream.hpp>
#include <thread>
#include <port>
#include <stdio>
#include <mdk/manager>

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

            thread::cut(w, 1, ev);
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

    unsigned get(void *buf, unsigned, unsigned num) override {
        return kb.take(buf, 0, num);
    }

    unsigned control(unsigned, String, void *, unsigned) override { return 0; }
    void status() override {}
};

class MouseStream : public IStream {
    PS2_MS &ms;
    u8 packet[3] = {};
    unsigned have = 0;

public:
    explicit MouseStream(PS2_MS &ms_): ms{ms_} {}

    unsigned open(String) override { return 1; }
    unsigned close(unsigned) override { return 0; }

    /**
     * 返回 3 字节事件：{ buttons, dx, dy }，dx/dy 是补码字节。
     * dy 已转换成屏幕坐标（正方向向下）。
     * 读取长度不足 3 或还没有完整包时返回 0。
     */
    unsigned get(void *buf, unsigned, unsigned n) override {
        if (!buf || n < 3) return 0;

        auto out = static_cast<u8 *>(buf);
        unsigned made = 0;

        while (made + 3 <= n) {
            while (have < 3) {
                const unsigned got = ms.take(packet + have, 0, 3 - have);
                if (!got) break;
                have += got;
            }

            if (have < 3) break;

            // 标准 PS/2 包的第 1 字节 bit3 恒为 1；不同步就丢掉一个字节。
            if (!(packet[0] & 0x08)) {
                packet[0] = packet[1];
                packet[1] = packet[2];
                have = 2;
                continue;
            }

            out[made++] = packet[0] & 0x07;
            out[made++] = packet[1];

            // PS/2 的 Y 正方向是“上”，屏幕坐标的 Y 正方向是“下”。
            int dy = -static_cast<int>(static_cast<signed char>(packet[2]));
            if (dy > 127) dy = 127;
            out[made++] = static_cast<u8>(dy);
            have = 0;
        }

        return made;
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
        if (kb) { sdm.regist(new KBStream{*kb}, String("kbd")); }
    }
};

class PS2MSConv : public Converter {
public:
    MatchDegree touch(KernelObj *obj) override {
        if (dynamic_cast<PS2_MS *>(obj)) return MatchDegree::MatchWell;
        return MatchDegree::Unknow;
    }
    void conv(KernelObj *obj) override {
        auto *ms = dynamic_cast<PS2_MS *>(obj);
        if (ms) sdm.regist(new MouseStream{*ms}, String("mouse"));
    }
};

KBStream *ps2_kbd_stream = nullptr;
void ps2_kbd_loop(size_t, void *) {
    while (1) thread::rest();
}

} // namespace 
