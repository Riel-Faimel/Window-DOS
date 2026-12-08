#ifndef __kernel_SrvDevMgr_SM_hpp
#define __kernel_SrvDevMgr_SM_hpp

#include <interface/srvdev/screen.hpp>
#include <interface/wm/wh.hpp>
#include <String>
#include <HL/container>

/**
 * ScreenManager：名字 -> Screen 的路由，和 SDM/DLS 同一层。
 *
 * 第一版只允许同一个 Screen 同时有一个打开者；ScreenHandle 只保存
 * ScreenManager 内部的 id，不把 Screen* 暴露给 ring3。
 */
class ScreenManager {
    struct Entry {
        Screen *screen;
        unsigned id;
        unsigned refs;
        String name;
        void (*on_release)();
    };

    rtl::list<Entry> space;
    rtl::list<ScreenHandle *> opened;
    unsigned id_count = 1;

    Entry *find_id(unsigned id);
    Screen *screen_of(ScreenHandle &);

public:
    ScreenManager() noexcept = default;

    void regist(Screen *, String = String{}, void (*on_release)() = nullptr);
    ScreenHandle *open(String);

    bool info(ScreenHandle &, unsigned &width, unsigned &height);
    bool present(ScreenHandle &, const u8 *pixels,
                 unsigned x, unsigned y, unsigned width, unsigned height);
    void flush(ScreenHandle &);
    void wait(ScreenHandle &);
    void close(ScreenHandle &);
    bool owns(ScreenHandle *);
};

extern ScreenManager screenmanager;

#endif
