namespace {

struct cluster_entry {
    unsigned size;
    unsigned attr;
    unsigned name_len;
    char name[];

    char operator [] (unsigned i) const {
        if (i >= name_len) return '\0';
        return name[i];
    }
};

struct PrintCall {
    const char *str;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct RunThreadCall {
    void (*fn)(size_t, void *);
    size_t argc;
    void *argv;
    size_t time;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct StreamOpenCall {
    const char *name;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct StreamReadCall {
    SDMHandle *win;
    void *buf;
    unsigned n;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct StreamReadPlainCall {
    SDMHandle *win;
    void *buf;
    unsigned n;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterOpenCall {
    const char *path;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterReadCall {
    CDMHandle *win;
    void *buf;
    unsigned n;
    unsigned off;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct StreamCloseCall {
    SDMHandle *win;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterCloseCall {
    CDMHandle *win;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterWriteCall {
    CDMHandle *win;
    void *buf;
    unsigned n;
    unsigned off;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterListCall {
    CDMHandle *win;
    char *out;
    unsigned bytes;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterCreateCall {
    const char *path;
    u32 attr;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ClusterDeleteCall {
    const char *path;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ExecCall {
    const char *path;
    size_t argc;
    void *argv;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct WaitCall {
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct AllocCall {
    size_t size;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct FreeCall {
    void *ptr;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ScreenOpenCall {
    const char *name;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ScreenInfoCall {
    ScreenHandle *win;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ScreenFlushCall {
    ScreenHandle *win;
    const u8 *pixels;
    unsigned x;
    unsigned y;
    unsigned w;
    unsigned h;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ScreenWaitCall {
    ScreenHandle *win;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

struct ScreenCloseCall {
    ScreenHandle *win;
    size_t &ret;
    size_t &flag;
    TCB *caller;
};

}

extern "C" void print_work(PrintCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.str) {
            c.flag |= 1u;
        } else {
            LocalDebugInfo(kout << "[p"
                << c.str[0] << c.str[1] << c.str[2] << "]";)
            kout << c.str;
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void run_thread_work(RunThreadCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = reinterpret_cast<size_t>(Multi_Channel_executor.run(
            c.fn, c.argc, c.argv, {}, c.time ? c.time : 1
        ));
        c.flag &= ~1u;
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void stream_open_work(StreamOpenCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.name) {
            c.flag |= 1u;
        } else {
            auto *win = window_manager.sdm_open(String{c.name});
            if (!win) {
                c.flag |= 1u;
            } else {
                c.ret = reinterpret_cast<size_t>(win);
                c.flag &= ~1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

static unsigned char read_leftover[8];
static unsigned read_leftover_n = 0;

extern "C" void stream_read_work(StreamReadCall &c) {
    // 上次 IntEvent 里没塞完的字节（比如方向键的 ESC [ A 三字节，
    // 而调用者只 read 了 1 字节）先交付，避免丢字节和“下一键才触发”。
    if (read_leftover_n > 0) {
        if (!c.buf) {
            c.ret = 0;
            c.flag |= 1u;
        } else {
            bool entered = false;
            if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

            unsigned n = c.n < read_leftover_n ? c.n : read_leftover_n;
            auto *out = static_cast<char *>(c.buf);
            for (unsigned i = 0; i < n; ++i) out[i] = static_cast<char>(read_leftover[i]);
            for (unsigned i = n; i < read_leftover_n; ++i)
                read_leftover[i - n] = read_leftover[i];
            read_leftover_n -= n;

            c.ret = n;
            c.flag &= ~1u;
            if (entered) imagememorymanager.back();
        }

        TCB *caller = c.caller;
        delete &c;
        Multi_Channel_executor.wake(0, caller);
        return;
    }

    size_t self = 0;
    asm volatile ("movl %%fs:8, %0" : "=r"(self));
    TCB *worker = reinterpret_cast<TCB *>(self);

    // 先挂请求再注册：regist 里可能立刻 dispatch，需要 req 已经就位。
    if (worker) worker->wait_handler = reinterpret_cast<size_t>(&c);
    if (c.win && worker) c.win->regist(worker);

    // 流在注册时已经把这次读接走（dispatch 清了 wait_handler）。
    if (worker && worker->wait_handler != reinterpret_cast<size_t>(&c)) return;

    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win || !c.buf) {
            c.flag |= 1u;
        } else {
            c.ret = sdm.read(*c.win, c.buf, c.n);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    const bool idle = !c.ret && !(c.flag & 1u);

    // 没数据：请求已经挂在 worker 上，等中断来取。
    if (idle) return;

    if (worker) worker->wait_handler = 0;

    TCB *caller = c.caller;
    delete &c;

    Multi_Channel_executor.wake(0, caller);
}

extern "C" void stream_read_plain_work(StreamReadPlainCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win || !c.buf) {
            c.flag |= 1u;
        } else if (read_leftover_n > 0) {
            unsigned n = c.n < read_leftover_n ? c.n : read_leftover_n;
            auto *out = static_cast<char *>(c.buf);
            for (unsigned i = 0; i < n; ++i) out[i] = static_cast<char>(read_leftover[i]);
            for (unsigned i = n; i < read_leftover_n; ++i)
                read_leftover[i - n] = read_leftover[i];
            read_leftover_n -= n;

            c.ret = n;
            c.flag &= ~1u;
        } else {
            // 不 regist、不等待：没有数据就返回 0。
            c.ret = sdm.read(*c.win, c.buf, c.n);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

// IntStream 的数据事件：把字节投递到挂起的读请求，然后唤醒调用者。
extern "C" void stream_read_data_work(IntEvent &ev) {
    auto *c = static_cast<StreamReadCall *>(ev.req);

    if (!c || !c->buf) {
        delete &ev;
        return;
    }

    bool entered = false;
    if (c->caller->pcb) entered = imagememorymanager.enter(c->caller->pcb->ms);

    unsigned n = ev.len;
    if (n > c->n) n = c->n;

    auto *out = static_cast<char *>(c->buf);
    for (unsigned i = 0; i < n; ++i) out[i] = static_cast<char>(ev.data[i]);

    // 事件比这次请求长：剩下的字节留给下一次 read，不能丢。
    if (ev.len > n) {
        unsigned extra = ev.len - n;
        if (extra > sizeof(read_leftover)) extra = sizeof(read_leftover);
        for (unsigned i = 0; i < extra; ++i)
            read_leftover[i] = ev.data[n + i];
        read_leftover_n = extra;
    }

    c->ret = n;
    c->flag &= ~1u;

    if (entered) imagememorymanager.back();

    TCB *caller = c->caller;
    delete c;
    delete &ev;

    Multi_Channel_executor.wake(0, caller);
}

extern "C" void stream_read_pump(void *arg, size_t tag) {
    if (!arg) return;

    if (tag) {
        stream_read_data_work(*static_cast<IntEvent *>(arg));
        return;
    }

    stream_read_work(*static_cast<StreamReadCall *>(arg));
}

extern "C" void cluster_open_work(ClusterOpenCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.path) {
            c.flag |= 1u;
        } else {
            auto *win = window_manager.cdm_open(String{c.path});
            if (!win) {
                c.flag |= 1u;
            } else {
                c.ret = reinterpret_cast<size_t>(win);
                c.flag &= ~1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_read_work(ClusterReadCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win || !c.buf) {
            c.flag |= 1u;
        } else {
            const unsigned got = driverletterspace.read(c.buf, c.win, c.n, c.off);
            if (got == static_cast<unsigned>(-1)) {
                c.flag |= 1u;
            } else {
                c.ret = got;
                c.flag &= ~1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void stream_close_work(StreamCloseCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win) {
            c.flag |= 1u;
        } else {
            window_manager.close(c.win);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_close_work(ClusterCloseCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win) {
            c.flag |= 1u;
        } else {
            window_manager.close(c.win);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_write_work(ClusterWriteCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win || !c.buf) {
            c.flag |= 1u;
        } else {
            const unsigned put = driverletterspace.write(c.buf, c.win, c.n, c.off);
            if (put == static_cast<unsigned>(-1)) {
                c.flag |= 1u;
            } else {
                c.ret = put;
                c.flag &= ~1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_list_work(ClusterListCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win || !c.out || !c.bytes) {
            c.flag |= 1u;
        } else {
            const auto *items = driverletterspace.list(c.win);
            if (!items) {
                c.flag |= 1u;
            } else {
                unsigned used = 0;
                for (auto &e : *items) {
                    const unsigned len = e.name.length();
                    const unsigned step = sizeof(cluster_entry) + ((len + 3u) & ~3u);
                    if (used + step > c.bytes) break;

                    auto *rec = reinterpret_cast<cluster_entry *>(c.out + used);
                    rec->size = static_cast<unsigned>(e.size);
                    rec->attr = e.attr;
                    rec->name_len = len;

                    char *name = c.out + used + sizeof(cluster_entry);
                    for (unsigned i = 0; i < len; ++i) name[i] = e.name.c_str()[i];
                    for (unsigned i = len; i < ((len + 3u) & ~3u); ++i) name[i] = 0;

                    used += step;
                }
                c.ret = items->size();
                c.flag &= ~1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_create_work(ClusterCreateCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.path) {
            c.flag |= 1u;
        } else {
            String full{c.path};
            auto part = full.split(':');
            if (part.size() < 2 || part[0].length() != 1) {
                c.flag |= 1u;
            } else {
                String root = part[0];
                root.append(':');
                root.append('\\');

                auto *win = window_manager.cdm_open(root);
                if (!win) {
                    c.flag |= 1u;
                } else {
                    class Guard {
                        CDMHandle *h;
                    public:
                        explicit Guard(CDMHandle *p) : h{p} {}
                        ~Guard() { if (h) { try { window_manager.close(h); } catch (...) {} } }
                        void close() {
                            CDMHandle *p = h;
                            h = nullptr;
                            if (p) window_manager.close(p);
                        }
                    } guard{win};

                    const unsigned re = driverletterspace.create(win, part[1], c.attr);
                    guard.close();
                    c.ret = re;
                    if (re != 0) c.flag |= 1u;
                    else c.flag &= ~1u;
                }
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_delete_work(ClusterDeleteCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.path) {
            c.flag |= 1u;
        } else {
            String full{c.path};
            auto part = full.split(':');
            if (part.size() < 2 || part[0].length() != 1) {
                c.flag |= 1u;
            } else {
                String root = part[0];
                root.append(':');
                root.append('\\');

                auto *win = window_manager.cdm_open(root);
                if (!win) {
                    c.flag |= 1u;
                } else {
                    class Guard {
                        CDMHandle *h;
                    public:
                        explicit Guard(CDMHandle *p) : h{p} {}
                        ~Guard() { if (h) { try { window_manager.close(h); } catch (...) {} } }
                        void close() {
                            CDMHandle *p = h;
                            h = nullptr;
                            if (p) window_manager.close(p);
                        }
                    } guard{win};

                    const unsigned re = driverletterspace.del(win, part[1]);
                    guard.close();
                    c.ret = re;
                    if (re != 0) c.flag |= 1u;
                    else c.flag &= ~1u;
                }
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void exec_work(ExecCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.path) {
            c.flag |= 1u;
        } else {
            const FexecExceptionCode code = taskmgr.exec(String{c.path}, c.argc, c.argv, c.caller->pcb);
            LocalDebugInfo(kout << "[X" << (int)code << "]";)
            c.ret = static_cast<size_t>(code);
            if (code != FexecExceptionCode::NoException) c.flag |= 1u;
            else c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void alloc_work(AllocCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.caller->pcb || !c.size) {
            c.flag |= 1u;
        } else {
            mem::MemAttr attr{};
            attr.ring = 3;
            attr.read = 1;
            attr.write = 1;
            attr.paged = 1;

            c.ret = reinterpret_cast<size_t>(
                memorymanager.alloc(c.caller->pcb->ms, c.size, attr)
            );
            if (c.ret) c.flag &= ~1u;
            else c.flag |= 1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void free_work(FreeCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.caller->pcb) {
            c.flag |= 1u;
        } else if (!c.ptr) {
            c.flag &= ~1u;
        } else if (memorymanager.dlloc(c.caller->pcb->ms, c.ptr, 0)) {
            c.flag &= ~1u;
        } else {
            c.ret = static_cast<size_t>(-1);
            c.flag |= 1u;
        }
    } catch (...) {
        c.ret = static_cast<size_t>(-1);
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void screen_open_work(ScreenOpenCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.caller->pcb || !entered || !c.name) {
            c.flag |= 1u;
        } else {
            String name{c.name};
            auto *handle = screenmanager.open(name);
            if (handle) {
                c.ret = reinterpret_cast<size_t>(handle);
                c.flag &= ~1u;
            } else {
                c.flag |= 1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void screen_info_work(ScreenInfoCall &c) {
    try {
        c.ret = 0;
        if (!screenmanager.owns(c.win)) {
            c.flag |= 1u;
        } else {
            unsigned width = 0;
            unsigned height = 0;
            if (screenmanager.info(*c.win, width, height)) {
                c.ret = (static_cast<size_t>(width) << 16) | height;
                c.flag &= ~1u;
            } else {
                c.flag |= 1u;
            }
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void screen_flush_work(ScreenFlushCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.caller->pcb || !entered || !c.pixels || !screenmanager.owns(c.win)) {
            c.flag |= 1u;
        } else if (screenmanager.present(
                       *c.win, c.pixels, c.x, c.y, c.w, c.h)) {
            c.flag &= ~1u;
        } else {
            c.flag |= 1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void screen_wait_work(ScreenWaitCall &c) {
    try {
        c.ret = 0;
        if (!screenmanager.owns(c.win)) {
            c.flag |= 1u;
        } else {
            screenmanager.wait(*c.win);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void screen_close_work(ScreenCloseCall &c) {
    try {
        c.ret = 0;
        if (!screenmanager.owns(c.win)) {
            c.flag |= 1u;
        } else {
            window_manager.close(c.win);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    TCB *caller = c.caller;
    delete &c;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void wait_work(WaitCall &c) {
    bool block = false;

    try {
        c.ret = 0;
        c.flag &= ~1u;

        PCB *self = c.caller->pcb;
        if (self && !self->child.empty()) block = true;
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    TCB *caller = c.caller;
    delete &c;

    if (block) return;
    Multi_Channel_executor.wake(0, caller);
}
