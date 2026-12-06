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
        if (!sdm || !c.name) {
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

extern "C" void stream_read_work(StreamReadCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!c.win || !c.buf) {
            c.flag |= 1u;
        } else {
            c.ret = sdm->read(*c.win, c.buf, c.n);
            c.flag &= ~1u;
        }
    } catch (...) {
        c.ret = 0;
        c.flag |= 1u;
    }

    if (entered) imagememorymanager.back();

    const bool idle = !c.ret && !(c.flag & 1u);

    TCB *caller = c.caller;
    delete &c;

    if (idle) return;
    Multi_Channel_executor.wake(0, caller);
}

extern "C" void cluster_open_work(ClusterOpenCall &c) {
    bool entered = false;
    if (c.caller->pcb) entered = imagememorymanager.enter(c.caller->pcb->ms);

    try {
        c.ret = 0;
        if (!driverletterspace || !c.path) {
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
        if (!c.win || !c.buf || !driverletterspace) {
            c.flag |= 1u;
        } else {
            const unsigned got = driverletterspace->read(c.buf, c.win, c.n, c.off);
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
        if (!c.win || !c.buf || !driverletterspace) {
            c.flag |= 1u;
        } else {
            const unsigned put = driverletterspace->write(c.buf, c.win, c.n, c.off);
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
        if (!c.win || !c.out || !c.bytes || !driverletterspace) {
            c.flag |= 1u;
        } else {
            const auto *items = driverletterspace->list(c.win);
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
        if (!driverletterspace || !c.path) {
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
                    const unsigned re = driverletterspace->create(win, part[1], c.attr);
                    window_manager.close(win);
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
        if (!driverletterspace || !c.path) {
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
                    const unsigned re = driverletterspace->del(win, part[1]);
                    window_manager.close(win);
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
        if (!taskmgr || !c.path) {
            c.flag |= 1u;
        } else {
            const FexecExceptionCode code = taskmgr->exec(String{c.path}, c.argc, c.argv, c.caller->pcb);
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
