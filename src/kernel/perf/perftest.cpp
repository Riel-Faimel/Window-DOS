#include "perftest.hpp"

#ifdef PerfTest

#include <global/macro.hpp>
#include <stdio>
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

u32 ticks() {
    u32 lo = 0;
    asm volatile ("rdtsc" : "=a"(lo) :: "edx");
    return lo;
}

unsigned file_size(CDMHandle *h) {
    const auto *items = driverletterspace->list(h);
    if (!items || !items->size()) return 0;
    return static_cast<unsigned>((*items)[0].size);
}

void bench_open_close(const char *path, unsigned times) {
    const u32 t0 = ticks();

    for (unsigned i = 0; i < times; ++i) {
        auto *h = window_manager.cdm_open(String{path});
        if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }
        window_manager.close(h);
    }

    const u32 dt = ticks() - t0;
    kout << "[PERF] open+close x" << times
         << ": " << dt << " cycles, " << (dt / times) << "/op\n";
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

    kout << "[PERF] open x" << times << " (" << ok << " ok)"
         << ": " << dt << " cycles, " << (dt / (ok ? ok : 1)) << "/op\n";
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

    kout << "[PERF] list " << path << " (" << entries << " entries)"
         << ": cold " << first << ", warm " << last << " cycles\n";

    window_manager.close(h);
}

void bench_read(const char *path, unsigned chunk, unsigned rounds) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

    const unsigned size = file_size(h);
    if (!size) { window_manager.close(h); return; }

    u32 first = 0;
    u32 last = 0;

    for (unsigned r = 0; r < rounds; ++r) {
        const u32 t0 = ticks();

        for (unsigned off = 0; off < size; off += chunk) {
            const unsigned n = (size - off < chunk) ? (size - off) : chunk;
            driverletterspace->read(io_buf, h, off, n);
        }

        const u32 dt = ticks() - t0;

        if (!r) first = dt;
        last = dt;
    }

    kout << "[PERF] read chunk " << chunk << " (" << size << "B)"
         << ": cold " << first << ", warm " << last << " cycles\n";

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
    kout << "[PERF] open+read+close x" << times << " (" << ok << " ok)"
         << ": " << dt << " cycles, " << (dt / times) << "/op\n";
}

void bench_random(const char *path, unsigned times) {
    auto *h = window_manager.cdm_open(String{path});
    if (!h) { kout << "[PERF] open failed " << path << '\n'; return; }

    const unsigned size = file_size(h);
    if (!size) { window_manager.close(h); return; }

    unsigned seed = 0x12345;
    unsigned total = 0;

    const u32 t0 = ticks();
    for (unsigned i = 0; i < times; ++i) {
        seed = seed * 1103515245u + 12345u;
        const unsigned off = (seed >> 8) % size;
        const unsigned n = (size - off < 64) ? (size - off) : 64;
        total += driverletterspace->read(io_buf, h, off, n);
    }
    const u32 dt = ticks() - t0;

    kout << "[PERF] random 64B x" << times << " (" << total << "B)"
         << ": " << dt << " cycles, " << (dt / times) << "/op\n";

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

    kout << "[PERF] drop(0x1000) -> " << static_cast<unsigned>(dropped) << "B"
         << ": " << dt << " cycles\n";

    t0 = ticks();
    for (unsigned off = 0; off < size; off += step) {
        const unsigned n = (size - off < step) ? (size - off) : step;
        driverletterspace->read(io_buf, h, off, n);
    }
    const u32 dt2 = ticks() - t0;

    kout << "[PERF] read after drop: " << dt2 << " cycles\n";

    window_manager.close(h);
}

}

void perf_main(size_t, void *) {
    tee_sink.bind(kout.change(&tee_sink));

    kout << "\n[PERF] ---- start ----\n";
    kout << "[PERF] cycles via rdtsc, cold = first pass, warm = last pass\n";

    const char *file = "B:\\INIT.COM";

    bench_open_close(file, 0x64);
    bench_open(file, 0x64);
    bench_list("B:\\", 0x64);

    bench_read(file, 0x1, 2);
    bench_read(file, 0x10, 3);
    bench_read(file, 0x40, 4);
    bench_read(file, 0x100, 4);
    bench_read(file, 0x200, 4);
    bench_read(file, 0x400, 4);
    bench_read(file, 0x5DC, 3);

    bench_reopen(file, 0x64);

    bench_random(file, 0x3E8);
    bench_drop(file);

    kout << "[PERF] ---- done ----\n";

    thread::exit();
}

#endif
