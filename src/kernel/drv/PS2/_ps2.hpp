#include "ps2.hpp"
#include <port>
#include <stdio>
#include <global/macro.hpp>
#include <id/id.hpp>
#include <interface/hardev/drvhead.hpp>
#include <interface/knlobj/knlobj.hpp>
#include <interface/srvdev/stream.hpp>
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
 * 每个打开者有自己的缓冲（open 返回的 handle 就是下标 + 1），驱动里现成的
 * 字节通过 refill() 一次分发到所有打开者的缓冲；get 只从自己那个缓冲取，
 * 所以多个打开者各读各的，互不抢字节。
 */
class KBStream : public Stream {
    static constexpr unsigned slot_cap = 256;

    struct Slot {
        rtl::queue<u8> q;
        bool used = false;
    };

    PS2_KB &kb;
    rtl::array<Slot> slots;

    // 把驱动里现成的字节拉一批，广播到所有打开者的缓冲
    void refill() {
        u8 tmp[8];
        const unsigned got = kb.take(tmp, 0, sizeof tmp);
        LocalDebugInfo(if (got) kout << "[R" << (int)got << ":" << (int)tmp[0] << "]";)
        for (unsigned i = 0; i < got; ++i) {
            for (auto &s : slots) {
                if (s.used && s.q.size() < slot_cap) s.q.push(tmp[i]);
            }
        }
    }

public:
    explicit KBStream(PS2_KB &kb_): kb{kb_}, slots{} {}

    unsigned open(String) override {
        for (unsigned i = 0; i < slots.size(); ++i) {
            if (!slots[i].used) {
                slots[i].used = true;
                slots[i].q.clear();
                return i + 1;
            }
        }
        slots.append(Slot{});
        slots.back().used = true;
        return slots.size();
    }

    unsigned close(unsigned handle) override {
        if (handle == 0 || handle > slots.size()) return ~0u;
        Slot &s = slots[handle - 1];
        s.used = false;
        s.q.clear();
        return 0;
    }

    unsigned send(void *, unsigned, unsigned) override { return 0; }

    unsigned get(void *buf, unsigned handle, unsigned num) override {
        if (!buf || num == 0 || handle == 0 || handle > slots.size()) return 0;

        Slot &s = slots[handle - 1];
        if (!s.used) return 0;

        refill();

        auto *out = static_cast<u8 *>(buf);
        unsigned got = 0;
        while (got < num && !s.q.empty()) out[got++] = s.q.pop();
        LocalDebugInfo(if (got) kout << "[P" << (int)got << ":" << (int)out[0] << "]";)
        return got;
    }

    void control() override {}
    void status() override {}
};

