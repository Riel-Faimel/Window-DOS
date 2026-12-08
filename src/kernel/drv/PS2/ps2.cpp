#pragma GCC optimize("Os")
#include "_ps2.hpp"

extern "C" {

void ps2_handler();
unsigned ps2_saved_eax = 0;
unsigned ps2_saved_eip = 0;
unsigned ps2_saved_cs = 0;
u8 ps2_irq_source = 0;
void ps2_kbd_dispatch_work() {
    if (ps2_kbd_stream) ps2_kbd_stream->dispatch();
}
__attribute__((naked))
void ps2_kbd_dispatch_stub() {
    asm volatile (
        "popl %%eax\n"          // argv
        "popl %%ecx\n"          // num
        "call ps2_kbd_dispatch_work\n"
        "movl (%%esp), %%eax\n" // 旧 ip
        "addl $8, %%esp\n"
        "jmp *%%eax\n"
        ::: "memory");
}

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
    config |= 0x03;  // IRQ1 键盘 + IRQ12 鼠标
    config &= ~0x10; // 打开鼠标时钟
    outb(0x60, CMD);
    io_wait();
    outb(config, DATA);
    io_wait();
    outb(0xAE, CMD); // 键盘口
    io_wait();
    outb(0xA8, CMD); // 鼠标口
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

    // 鼠标：set defaults + enable data reporting。ACK 暂时读掉即可。
    auto aux_write = [](u8 value) {
        outb(0xD4, CMD);
        io_wait();
        outb(value, DATA);
        io_wait();
    };
    auto aux_read = []() -> u8 {
        for (unsigned i = 0; i < 100000u; ++i)
            if (inb(CMD) & 0x01) return inb(DATA);
        return 0;
    };

    aux_write(0xF6);
    (void)aux_read();
    aux_write(0xF4);
    (void)aux_read();

    return true;
}

InsideModuleRecord PDevDrv head {
    ProgIFIndex::ISA_PS2_KM,
    pds::DeviceInfo::ClassType::input,
    [] (pds::DeviceInfo *) -> DeviceDriver *{ return new ps2; }
};

InsideModuleRecord KrnlObj conv { [] () -> Converter *{ return new PS2KBConv; } };
InsideModuleRecord KrnlObj msconv { [] () -> Converter *{ return new PS2MSConv; } };

ps2 *ps2::self = nullptr;

ps2::ps2() {
    self = this;
    interrupt_distributor.reg_irq(&ps2_handler, IRQ::keyboard);
    interrupt_distributor.reg_irq(&ps2_handler, IRQ::PS_2);
    if(init())return;
    LocalDebugInfo(else kout << "[PS2] Init Failed\n";)
}

void ps2::ps2_handler_c(){
    if (!self) return;
    u8 status = inb(CMD);
    u8 data = inb(DATA);
    ps2_irq_source = (status & 0x20) ? 1 : 0;
    LocalDebugInfo(
        kout << "\n[K" << (int)status << ":" << (int)data
             << " cs:eip=" << (int)ps2_saved_cs << ":" << (int)ps2_saved_eip
             << " eax=" << (int)ps2_saved_eax << "]";
    )
    if (status & 0x20) {
        if (self->ms) static_cast<PS2_MS *>(self->ms)->input(data);
    } else {
        if (self->kb) static_cast<PS2_KB *>(self->kb)->input(data);
    }
}

void ps2::work() {
    auto *kbd = new PS2_KB;
    auto *mse = new PS2_MS;
    kb = kbd;
    ms = mse;
    kid = krnlobjmgr.append(kbd);
    mid = krnlobjmgr.append(mse);
}

void ps2::off() {
    // delete obj
    kb = nullptr;
    ms = nullptr;
    krnlobjmgr.delet_(kid);
    krnlobjmgr.delet_(mid);
}

KBStream::KBStream(PS2_KB &kb_): kb{kb_}, slots{}, waiters{} {
    worker = Multi_Channel_executor.run(ps2_kbd_loop, 0, nullptr, {}, 1, 0);
    if (!worker) return;
    ps2_kbd_stream = this;
    Multi_Channel_executor.reg_int(0, worker, (void *)&ps2_kbd_dispatch_stub);
    kb.regist(worker);
}

void PS2_KB::input(u8 data) {
    buffer.push(data);
    if (worker && worker->int_handler)
        Multi_Channel_executor.cut(0, worker, 0, nullptr);
}

unsigned PS2_KB::take(void *buf, unsigned, unsigned num) {
    if (!buf || num == 0) return 0;

    auto out = static_cast<char *>(buf);
    unsigned count = 0;

    while (count < num && !buffer.empty()) {
        u8 data = buffer.front();

        if (skip) {
            (void)buffer.pop();
            skip--;
            continue;
        }
        if (data == 0xE1) {
            (void)buffer.pop();
            skip = 5;
            extended = false;
            continue;
        }
        if (data == 0xE0) {
            (void)buffer.pop();
            extended = true;
            continue;
        }

        bool released = data & 0x80;
        u8 code = data & 0x7F;

        if (extended) {
            switch (code) {
            case 0x1D:
                (void)buffer.pop();
                extended = false;
                ctrl = !released;
                continue;
            case 0x38:
                (void)buffer.pop();
                extended = false;
                alt = !released;
                continue;
            default:
                break;
            }
            if (released) {
                (void)buffer.pop();
                extended = false;
                continue;
            }

            const ps2_seq &seq = ps2_ext_seq[code];
            if (!seq.data || seq.len == 0) {
                (void)buffer.pop();
                extended = false;
                continue;
            }
            if (count + seq.len > num)
                break;

            (void)buffer.pop();
            extended = false;
            for (unsigned i = 0; i < seq.len; i++)
                out[count++] = seq.data[i];
            continue;
        }

        switch (code) {
        case 0x2A:
            (void)buffer.pop();
            left_shift = !released;
            continue;
        case 0x36:
            (void)buffer.pop();
            right_shift = !released;
            continue;
        case 0x1D:
            (void)buffer.pop();
            ctrl = !released;
            continue;
        case 0x38:
            (void)buffer.pop();
            alt = !released;
            continue;
        case 0x3A:
            (void)buffer.pop();
            if (!released) caps = !caps;
            continue;
        default:
            break;
        }

        if (released) {
            (void)buffer.pop();
            continue;
        }

        bool shift = left_shift || right_shift;
        char ch = shift ? shift_code2ascii[code] : 0;
        if (!ch) ch = code2ascii[code];
        if (!ch) {
            (void)buffer.pop();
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
            (void)buffer.pop();
            continue;
        }

        if (count + 1 > num)
            break;

        (void)buffer.pop();
        out[count++] = ch;
    }
    return count;
}