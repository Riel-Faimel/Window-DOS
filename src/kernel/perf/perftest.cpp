#include "perftest.hpp"

#ifdef PerfTest

#define VGAPerfTest

#include <global/macro.hpp>
#include <stdio>
#include <port>
#include <drv/com/com.hpp>
#include <WM/wm.hpp>
#include <SrvDevMgr/DLS.hpp>
#include <interface/srvdev/cluster.hpp>
#include <thread>

namespace {

class tee_output : public OBackend {
    OBackend *first = nullptr;

public:
    void bind(OBackend *backend) { first = backend; }

    void write(const char *buf, size_t len) override {
        if (first) first->write(buf, len);
        comout.write(buf, len);
    }
};

tee_output tee_sink;
char io_buf[4096];
u32 tsc_mhz = 0;

u32 ticks() {
    u32 lo = 0;
    asm volatile ("rdtsc" : "=a"(lo) :: "edx");
    return lo;
}

u16 pit_now() {
    outb(0x00, 0x43);
    const u16 lo = inb(0x40);
    const u16 hi = inb(0x40);
    return static_cast<u16>(lo | (hi << 8));
}

void bench_clock() {
    const u16 p0 = pit_now();
    const u32 c0 = ticks();

    u16 p1 = p0;
    while (static_cast<u16>(p0 - p1) < 50000) p1 = pit_now();

    const u32 c1 = ticks();

    tsc_mhz = (c1 - c0) / 0xA3B1;
}

#ifdef VGAPerfTest
void put_time(u32 cycles) {
    if (!tsc_mhz) { kout << cycles << " cyc\n"; return; }

    if (cycles >= tsc_mhz) kout << (cycles / tsc_mhz) << " us\n";
    else kout << (cycles * 1000 / tsc_mhz) << " ns\n";
}

void put_speed(u32 cycles, unsigned bytes) {
    if (!tsc_mhz || !cycles || !bytes) { kout << "?\n"; return; }

    unsigned per_byte = (cycles + bytes - 1) / bytes;
    if (!per_byte) per_byte = 1;

    kout << (tsc_mhz / per_byte) << " MB/s\n";
}

void put_clock() {
    kout << "[PERF] tsc " << tsc_mhz << " Mhz\n";
}

#else

void put_time(u32 cycles) {
    kout << cycles << " cycles\n";
}

void put_speed(u32 cycles, unsigned bytes) {
    kout << cycles << " cycles / " << bytes << " bytes\n";
}

void put_clock() {
    kout << "[PERF] tsc " << tsc_mhz << " Mhz\n";
}

#endif

unsigned file_size(CDMHandle *h) {
    const auto *items = driverletterspace->list(h);
    if (!items || !items->size()) return 0;
    return static_cast<unsigned>((*items)[0].size);
}

void bench_open_close(const char *path, unsigned times) {
    u32 first_open = 0;
    u32 rest_open = 0;
    u32 first_close = 0;
    u32 rest_close = 0;

    for (unsigned i = 0; i < times; ++i) {
        const u32 t0 = ticks();
        auto *h = window_manager.cdm_open(String{path});
        const u32 t1 = ticks();

        if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

        window_manager.close(h);
        const u32 t2 = ticks();

        if (!i) { first_open = t1 - t0; first_close = t2 - t1; }
        else { rest_open += t1 - t0; rest_close += t2 - t1; }
    }

    kout << "[PERF] open cold ";
    put_time(first_open);
    kout << "[PERF] open warm ";
    put_time(rest_open / (times - 1));
    kout << "[PERF] close cold ";
    put_time(first_close);
    kout << "[PERF] close warm ";
    put_time(rest_close / (times - 1));
}

void bench_open(const char *path, unsigned times) {
    CDMHandle *held[128];
    if (times > 128) times = 128;

    const u32 t0 = ticks();
    for (unsigned i = 0; i < times; ++i) held[i] = window_manager.cdm_open(String{path});
    const u32 dt = ticks() - t0;

    unsigned ok = 0;
    for (unsigned i = 0; i < times; ++i) {
        if (!held[i]) continue;
        ++ok;
        window_manager.close(held[i]);
    }

    kout << "[PERF] open ";
    put_time(dt / (ok ? ok : 1));
}

void bench_list(const char *path, unsigned times) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

    u32 first = 0;
    u32 last = 0;
    unsigned entries = 0;

    for (unsigned i = 0; i < times; ++i) {
        const u32 t0 = ticks();
        const auto *items = driverletterspace->list(h);
        const u32 dt = ticks() - t0;

        entries = items ? static_cast<unsigned>(items->size()) : 0;
        if (!i) first = dt;
        last = dt;
    }

    kout << "[PERF] list " << entries << " entries cold ";
    put_time(first);

    kout << "[PERF] list " << entries << " entries warm ";
    put_time(last);

    window_manager.close(h);
}

void bench_read(const char *path, unsigned chunk, unsigned rounds) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

    const unsigned size = file_size(h);
    if (!size) { window_manager.close(h); return; }

    u32 last = 0;

    for (unsigned r = 0; r < rounds; ++r) {
        const u32 t0 = ticks();

        for (unsigned off = 0; off < size; off += chunk) {
            const unsigned n = (size - off < chunk) ? (size - off) : chunk;
            driverletterspace->read(io_buf, h, off, n);
        }

        last = ticks() - t0;
    }

    kout << "[PERF] read " << chunk << "B/" << size << "B ";
    put_speed(last, size);

    window_manager.close(h);
}

void bench_reopen(const char *path, unsigned times) {
    u8 one = 0;

    const u32 t0 = ticks();
    unsigned ok = 0;

    for (unsigned i = 0; i < times; ++i) {
        auto *h = window_manager.cdm_open(String{path});
        if (!h) break;

        if (driverletterspace->read(&one, h, 0, 1) == 1) ++ok;
        window_manager.close(h);
    }

    const u32 dt = ticks() - t0;

    kout << "[PERF] open+read+close " << ok << "x ";
    put_time(dt / times);
}

void bench_random(const char *path, unsigned times) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

    const unsigned size = file_size(h);
    if (!size) { window_manager.close(h); return; }

    unsigned seed = 0x12345;

    const u32 t0 = ticks();
    for (unsigned i = 0; i < times; ++i) {
        seed = seed * 1103515245u + 12345u;
        const unsigned off = (seed >> 8) % size;
        const unsigned n = (size - off < 64) ? (size - off) : 64;
        driverletterspace->read(io_buf, h, off, n);
    }
    const u32 dt = ticks() - t0;

    kout << "[PERF] random 64B ";
    put_time(dt / times);

    window_manager.close(h);
}

void bench_drop(const char *path) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

    const unsigned size = file_size(h);
    if (!size) { window_manager.close(h); return; }

    constexpr unsigned step = 1024;

    for (unsigned off = 0; off < size; off += step) {
        const unsigned n = (size - off < step) ? (size - off) : step;
        driverletterspace->read(io_buf, h, off, n);
    }

    u32 t0 = ticks();
    const size_t dropped = driverletterspace->drop(0x1000);
    const u32 dt = ticks() - t0;

    kout << "[PERF] drop " << static_cast<unsigned>(dropped) << "B ";
    put_time(dt);

    t0 = ticks();
    for (unsigned off = 0; off < size; off += step) {
        const unsigned n = (size - off < step) ? (size - off) : step;
        driverletterspace->read(io_buf, h, off, n);
    }
    const u32 dt2 = ticks() - t0;

    kout << "[PERF] refill " << size << "B ";
    put_speed(dt2, size);

    window_manager.close(h);
}

}

void bench_verify(const char *path) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] verify open failed\n"; return; }

    const unsigned size = file_size(h);
    if (!size) { window_manager.close(h); return; }

    unsigned sum = 0;

    for (unsigned off = 0; off < size; off += 0x400) {
        const unsigned n = (size - off < 0x400) ? (size - off) : 0x400;
        const unsigned got = driverletterspace->read(io_buf, h, off, n);

        for (unsigned i = 0; i < got; ++i)
            sum = sum * 31u + static_cast<u8>(io_buf[i]);
    }

    kout << "[PERF] file " << size << "B sum " << sum << '\n';

    window_manager.close(h);
}

void bench_containers() {
    constexpr unsigned n = 0x1000;

    {
        rtl::list<unsigned> l;

        u32 t0 = ticks();
        for (unsigned i = 0; i < n; ++i) l.append(i);
        u32 dt = ticks() - t0;
        kout << "[PERF] list append ";
        put_time(dt / n);

        unsigned sum = 0;
        t0 = ticks();
        for (auto v : l) sum += v;
        dt = ticks() - t0;
        kout << "[PERF] list iter ";
        put_time(dt / n);

        io_buf[0] = static_cast<char>(sum & 0xFF);
    }

    {
        constexpr unsigned batch = 0x40;
        constexpr unsigned rounds = 0x40;
        rtl::list<unsigned> l;

        u32 t0 = ticks();
        for (unsigned r = 0; r < rounds; ++r) {
            for (unsigned i = 0; i < batch; ++i) l.append(i);
            l.clear();
        }
        u32 dt = ticks() - t0;
        kout << "[PERF] list churn ";
        put_time(dt / (batch * rounds));
    }

    {
        rtl::array<unsigned> a;

        u32 t0 = ticks();
        for (unsigned i = 0; i < n; ++i) a.append(i);
        u32 dt = ticks() - t0;
        kout << "[PERF] array append ";
        put_time(dt / n);
    }

    {
        rtl::static_array<unsigned> a(n);

        u32 t0 = ticks();
        for (unsigned i = 0; i < n; ++i) a.append(i);
        u32 dt = ticks() - t0;
        kout << "[PERF] static_array append ";
        put_time(dt / n);
    }

    {
        rtl::CyBack<unsigned, 0x80> q;

        u32 t0 = ticks();
        for (unsigned i = 0; i < n; ++i) {
            q.push(i);
            q.pop();
        }
        u32 dt = ticks() - t0;
        kout << "[PERF] cyback push+pop ";
        put_time(dt / n);
    }
}

void perf_main(size_t, void *) {
#ifndef VGAPerfTest
    tee_sink.bind(kout.change(&tee_sink));
#endif

    bench_clock();

    kout << "\n[PERF] ---- start ----\n";

    const char *file = "B:\\INIT.COM";

    bench_open_close(file, 0x64);
    bench_open(file, 0x64);
    bench_list("B:\\", 0x64);

    bench_read(file, 0x1, 2);
    bench_read(file, 0x40, 4);
    bench_read(file, 0x400, 4);

    bench_reopen(file, 0x64);

    bench_random(file, 0x3E8);
    bench_drop(file);

    bench_verify(file);
    bench_containers();

    put_clock();

    kout << "[PERF] ---- done ----\n";

    thread::exit();
}

#endif
