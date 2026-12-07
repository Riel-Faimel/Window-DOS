#pragma GCC optimize("Os")
#include <global/macro.hpp>
#include "_ps2.hpp"
#include <SrvDevMgr/SDM.hpp>
extern "C" void ps2_handler();

extern "C" {
    unsigned ps2_saved_eax = 0;
    unsigned ps2_saved_eip = 0;
    unsigned ps2_saved_cs = 0;
}

bool init(){
    unsigned time_count = 0;
    outb(0xAD, CMD);
    io_wait();
    
    outb(0xA7, CMD);
    io_wait();
    
    // 清空输出缓冲区
    while (inb(CMD) & 0x01) {
        inb(DATA);
        io_wait();
        time_count++;
        if(time_count > 0x100){
            kout << "time out\n";
            return false;
        }
    }
    
    // 读取配置字节
    outb(0x20, CMD);
    io_wait();
    unsigned char config = inb(DATA);
    config |= 0x01;
    config &= ~0x10; // 禁用鼠标中断
    outb(0x60, CMD);
    io_wait();
    outb(config, DATA);
    io_wait();
    outb(0xAE, CMD);
    io_wait();

    while (inb(CMD) & 0x01) {
        inb(DATA);
        io_wait();
        time_count++;
        if(time_count > 0x100){
            kout << "time out\n";
            return false;
        }
    }
    return true;
}

InsideModuleRecord PDevDrv head {
    ProgIFIndex::ISA_PS2_KM,
    pds::DeviceInfo::ClassType::input,
    [] (pds::DeviceInfo *) -> DeviceDriver *{ return new ps2; }
};

ps2 *ps2::self = nullptr;

ps2::ps2() {
    self = this;
    interrupt_distributor.reg_irq(&ps2_handler, IRQ::keyboard);
    if(init())return;
    else kout << "[WARNING] ps2 Failed\n";
}

void ps2::ps2_handler_c(){
    u8 status = inb(CMD);
    u8 data = inb(DATA);
    LocalDebugInfo(
        kout << "\n[K" << (int)status << ":" << (int)data
             << " cs:eip=" << (int)ps2_saved_cs << ":" << (int)ps2_saved_eip
             << " eax=" << (int)ps2_saved_eax << "]";
    )
    if (status & 0x20) {
        self->mouse_buffer.push(data);
    } else {
        self->buffer.push(data);
        if (self->kbd) self->kbd->dispatch();
    }
}

void ps2::work() {
    auto kb = new PS2_KB{*this};
    kid = krnlobjmgr.append(kb);
    mid = krnlobjmgr.append(new PS2_MS{*this});

    // 键盘不直接对外，而是产出一个流服务对象挂到 SDM，使用者按名字取。
    if (sdm) {
        kbd = new KBStream{*kb};
        sdm->regist(kbd, String("kbd"));
    }
}

void ps2::off() {
    // delete obj
    kbd = nullptr;
    buffer.clear();
    mouse_buffer.clear();
    krnlobjmgr.delet_(kid);
    krnlobjmgr.delet_(mid);
}

unsigned PS2_KB::take(void *buf, unsigned, unsigned num) {
    if (!buf || num == 0) return 0;

    auto out = static_cast<char *>(buf);
    unsigned count = 0;

    while (count < num && !drv.buffer.empty()) {
        u8 data = drv.buffer.front();

        if (skip) {
            (void)drv.buffer.pop();
            skip--;
            continue;
        }
        if (data == 0xE1) {
            (void)drv.buffer.pop();
            skip = 5;
            extended = false;
            continue;
        }
        if (data == 0xE0) {
            (void)drv.buffer.pop();
            extended = true;
            continue;
        }

        bool released = data & 0x80;
        u8 code = data & 0x7F;

        if (extended) {
            switch (code) {
            case 0x1D:
                (void)drv.buffer.pop();
                extended = false;
                ctrl = !released;
                continue;
            case 0x38:
                (void)drv.buffer.pop();
                extended = false;
                alt = !released;
                continue;
            default:
                break;
            }
            if (released) {
                (void)drv.buffer.pop();
                extended = false;
                continue;
            }

            const ps2_seq &seq = ps2_ext_seq[code];
            if (!seq.data || seq.len == 0) {
                (void)drv.buffer.pop();
                extended = false;
                continue;
            }
            if (count + seq.len > num)
                break;

            (void)drv.buffer.pop();
            extended = false;
            for (unsigned i = 0; i < seq.len; i++)
                out[count++] = seq.data[i];
            continue;
        }

        switch (code) {
        case 0x2A:
            (void)drv.buffer.pop();
            left_shift = !released;
            continue;
        case 0x36:
            (void)drv.buffer.pop();
            right_shift = !released;
            continue;
        case 0x1D:
            (void)drv.buffer.pop();
            ctrl = !released;
            continue;
        case 0x38:
            (void)drv.buffer.pop();
            alt = !released;
            continue;
        case 0x3A:
            (void)drv.buffer.pop();
            if (!released) caps = !caps;
            continue;
        default:
            break;
        }

        if (released) {
            (void)drv.buffer.pop();
            continue;
        }

        bool shift = left_shift || right_shift;
        char ch = shift ? shift_code2ascii[code] : 0;
        if (!ch) ch = code2ascii[code];
        if (!ch) {
            (void)drv.buffer.pop();
            continue;
        }

        if (caps) {
            if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
            else if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        }
        if (ctrl) {
            if (ch >= 'a' && ch <= 'z') ch = ch - 'a' + 1;
            else if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 1;
        }
        if (alt) {
            (void)drv.buffer.pop();
            continue;
        }

        if (count + 1 > num)
            break;

        (void)drv.buffer.pop();
        out[count++] = ch;
    }
    return count;
}