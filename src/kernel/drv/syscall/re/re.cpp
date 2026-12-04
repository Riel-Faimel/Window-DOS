#include <global/macro.hpp>
#include "syscall.hpp"
#include <WM/wm.hpp>
#include <SrvDevMgr/DLS.hpp>

SYSCALL_ENTRY(renewDOSsyscall, 0x2f, renewDOS_entry, NativeEax)

void renewDOSsyscall::handle(SyscallArgs &args) {
    switch (args.number) {
    case 0x01: { // print
        auto *str = reinterpret_cast<const char *>(args.arg0);
        if (!str) {
            args.error = true;
            break;
        }
        LocalDebugInfo(kout << "[T" << (int)str[0] << "]";)
        kout << str;
    } break;

    case 0x02: { // run thread
        args.ret = reinterpret_cast<size_t>(Multi_Channel_executor.run(
            reinterpret_cast<void (*)(size_t, void *)>(args.arg0),
            args.arg1,
            reinterpret_cast<void *>(args.arg2),
            {},
            args.arg3 ? args.arg3 : 1
        ));
    } break;

    case 0x03: { // stream open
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

    case 0x04: { // stream read
        auto *win = reinterpret_cast<SDMHandle *>(args.arg0);
        auto *buf = reinterpret_cast<void *>(args.arg1);
        if (!win || !buf) {
            args.error = true;
            break;
        }
        args.ret = sdm->read(*win, buf, static_cast<unsigned>(args.arg2));
        LocalDebugInfo(if (args.ret) kout << "[S" << (int)args.ret << "]";)
    } break;

    case 0x05: {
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

    case 0x06: {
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

    case 0x07: {
        auto *win = reinterpret_cast<SDMHandle *>(args.arg0);
        if (!win) {
            args.error = true;
            break;
        }
        window_manager.close(win);
        args.ret = 0;
    } break;

    case 0x08: {
        auto *win = reinterpret_cast<CDMHandle *>(args.arg0);
        if (!win) {
            args.error = true;
            break;
        }
        window_manager.close(win);
        args.ret = 0;
    } break;

    case 0x09: {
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

    default:
        args.error = true;
        break;
    }
}
