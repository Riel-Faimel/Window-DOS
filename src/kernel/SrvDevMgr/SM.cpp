#include "_SM.hpp"
#include <WM/wm.hpp>

ScreenManager screenmanager;

void ScreenHandle::flush() {
    screenmanager.flush(*this);
}

ScreenHandle::~ScreenHandle() {
    screenmanager.close(*this);
}

ScreenManager::Entry *ScreenManager::find_id(unsigned id) {
    for (auto &e : space)
        if (e.id == id) return &e;
    return nullptr;
}

Screen *ScreenManager::screen_of(ScreenHandle &handle) {
    auto *entry = find_id(handle.scr_id);
    return entry ? entry->screen : nullptr;
}

void ScreenManager::regist(Screen *screen, String name, void (*on_release)()) {
    if (!screen) return;

    // 同名先到先得，和 SDM 的行为一致。
    for (auto &e : space)
        if (e.name == name) return;

    space.append(Entry{
        screen,
        id_count++,
        0,
        name,
        on_release,
    });
}

ScreenHandle *ScreenManager::open(String name) {
    Entry *entry = nullptr;

    if (name.empty()) {
        // 没有显式名字时选第一个注册的 Screen，方便只有一块屏幕的机器。
        for (auto &e : space) {
            entry = &e;
            break;
        }
    } else {
        for (auto &e : space) {
            if (e.name == name) {
                entry = &e;
                break;
            }
        }
    }

    if (!entry || entry->refs) return nullptr;

    auto *handle = new ScreenHandle{entry->id};
    if (!handle) return nullptr;

    entry->refs = 1;
    opened.append(handle);

    if (!window_manager.append(handle)) {
        opened.remove(handle);
        entry->refs = 0;
        delete handle;
        return nullptr;
    }

    return handle;
}

bool ScreenManager::info(ScreenHandle &handle, unsigned &width, unsigned &height) {
    auto *screen = screen_of(handle);
    if (!screen) return false;

    width = screen->width();
    height = screen->height();
    return true;
}

bool ScreenManager::present(ScreenHandle &handle, const u8 *pixels,
                            unsigned x, unsigned y,
                            unsigned width, unsigned height) {
    if (!pixels) return false;

    auto *screen = screen_of(handle);
    if (!screen) return false;

    const unsigned screen_width = screen->width();
    const unsigned screen_height = screen->height();

    if (!width || !height) return true;
    if (x >= screen_width || y >= screen_height) return true;
    if (width > screen_width - x) width = screen_width - x;
    if (height > screen_height - y) height = screen_height - y;

    for (unsigned row = 0; row < height; ++row) {
        auto &line = (*screen)[y + row];
        const u8 *src = pixels + (y + row) * screen_width + x;
        for (unsigned col = 0; col < width; ++col)
            line[x + col] = Screen::Pixel{static_cast<u32>(src[col])};
    }

    screen->flush();
    return true;
}

void ScreenManager::flush(ScreenHandle &handle) {
    auto *screen = screen_of(handle);
    if (screen) screen->flush();
}

void ScreenManager::wait(ScreenHandle &handle) {
    auto *screen = screen_of(handle);
    if (screen) screen->wait();
}

void ScreenManager::close(ScreenHandle &handle) {
    for (auto &e : space) {
        if (e.id != handle.scr_id) continue;

        if (e.refs) {
            --e.refs;
            if (!e.refs && e.on_release) e.on_release();
        }
        break;
    }

    opened.remove(&handle);
}

bool ScreenManager::owns(ScreenHandle *handle) {
    if (!handle) return false;

    for (auto *h : opened)
        if (h == handle) return true;
    return false;
}
