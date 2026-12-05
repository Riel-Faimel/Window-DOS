#include "syscall.hpp"

SYSCALL_ENTRY(renewDOSsyscall, 0x2f, renewDOS_entry, NativeEax)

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

}

void renewDOSsyscall::handle(SyscallArgs &args) {
    switch (args.number) {
    case syscall::re::print: {
        auto *str = reinterpret_cast<const char *>(args.arg0);
        if (!str) {
            args.error = true;
            break;
        }
        LocalDebugInfo(kout << "[T" << (int)str[0] << "]";)
        kout << str;
    } break;
    case syscall::re::run_thread: {
        args.ret = reinterpret_cast<size_t>(Multi_Channel_executor.run(
            reinterpret_cast<void (*)(size_t, void *)>(args.arg0),
            args.arg1,
            reinterpret_cast<void *>(args.arg2),
            {},
            args.arg3 ? args.arg3 : 1
        ));
    } break;
    case syscall::re::stream_open: {
        auto *name = reinterpret_cast<const char *>(args.arg0);
        if (!sdm || !name) {
            args.error = true;
            break;
        }

        auto *win = window_manager.sdm_open(String{name});
        if (!win) {
            args.error = true;
            break;
        }
        args.ret = reinterpret_cast<size_t>(win);
    } break;
    case syscall::re::stream_read: {
        auto *win = reinterpret_cast<SDMHandle *>(args.arg0);
        auto *buf = reinterpret_cast<void *>(args.arg1);
        if (!win || !buf) {
            args.error = true;
            break;
        }
        args.ret = sdm->read(*win, buf, static_cast<unsigned>(args.arg2));
        LocalDebugInfo(if (args.ret) kout << "[S" << (int)args.ret << "]";)
    } break;
    case syscall::re::cluster_open: {
        auto *path = reinterpret_cast<const char *>(args.arg0);
        if (!driverletterspace || !path) {
            args.error = true;
            break;
        }

        auto *win = window_manager.cdm_open(String{path});
        if (!win) {
            args.error = true;
            break;
        }
        args.ret = reinterpret_cast<size_t>(win);
    } break;
    case syscall::re::cluster_read: {
        auto *win = reinterpret_cast<CDMHandle *>(args.arg0);
        auto *buf = reinterpret_cast<void *>(args.arg1);
        if (!win || !buf || !driverletterspace) {
            args.error = true;
            break;
        }

        const unsigned got = driverletterspace->read(
            buf,
            win,
            static_cast<unsigned>(args.arg2),
            static_cast<unsigned>(args.arg3)
        );
        if (got == static_cast<unsigned>(-1)) {
            args.error = true;
            break;
        }
        args.ret = got;
    } break;
    case syscall::re::stream_close: {
        auto *win = reinterpret_cast<SDMHandle *>(args.arg0);
        if (!win) {
            args.error = true;
            break;
        }
        window_manager.close(win);
        args.ret = 0;
    } break;
    case syscall::re::cluster_close: {
        auto *win = reinterpret_cast<CDMHandle *>(args.arg0);
        if (!win) {
            args.error = true;
            break;
        }
        window_manager.close(win);
        args.ret = 0;
    } break;
    case syscall::re::cluster_write: {
        auto *win = reinterpret_cast<CDMHandle *>(args.arg0);
        auto *buf = reinterpret_cast<void *>(args.arg1);
        if (!win || !buf || !driverletterspace) {
            args.error = true;
            break;
        }

        const unsigned put = driverletterspace->write(
            buf,
            win,
            static_cast<unsigned>(args.arg2),
            static_cast<unsigned>(args.arg3)
        );
        if (put == static_cast<unsigned>(-1)) {
            args.error = true;
            break;
        }
        args.ret = put;
    } break;
    case syscall::re::cluster_list: {
        auto *win = reinterpret_cast<CDMHandle *>(args.arg0);
        auto *out = reinterpret_cast<char *>(args.arg1);
        const unsigned bytes = static_cast<unsigned>(args.arg2);
        if (!win || !out || !bytes || !driverletterspace) {
            args.error = true;
            break;
        }

        const auto *items = driverletterspace->list(win);
        if (!items) {
            args.error = true;
            break;
        }

        unsigned used = 0;
        for (auto &e : *items) {
            const unsigned len = e.name.length();
            const unsigned step = sizeof(cluster_entry) + ((len + 3u) & ~3u);
            if (used + step > bytes) break;

            auto *rec = reinterpret_cast<cluster_entry *>(out + used);
            rec->size = static_cast<unsigned>(e.size);
            rec->attr = e.attr;
            rec->name_len = len;

            char *name = out + used + sizeof(cluster_entry);
            for (unsigned i = 0; i < len; ++i) name[i] = e.name.c_str()[i];
            for (unsigned i = len; i < ((len + 3u) & ~3u); ++i) name[i] = 0;

            used += step;
        }
        args.ret = items->size();
    } break;
    case syscall::re::cluster_create:
    case syscall::re::cluster_delete: {
        auto *path = reinterpret_cast<const char *>(args.arg0);
        if (!driverletterspace || !path) {
            args.error = true;
            break;
        }

        String full{path};
        auto part = full.split(':');
        if (part.size() < 2 || part[0].length() != 1) {
            args.error = true;
            break;
        }

        String root = part[0];
        root.append(':');
        root.append('\\');

        auto *win = window_manager.cdm_open(root);
        if (!win) {
            args.error = true;
            break;
        }

        const unsigned re = (args.number == syscall::re::cluster_create)
            ? driverletterspace->create(win, part[1], static_cast<u32>(args.arg1))
            : driverletterspace->del(win, part[1]);

        window_manager.close(win);

        args.ret = re;
        args.error = re != 0;
    } break;
    default: {
        args.error = true;
    } break;
    }
}
