#include "SDM.hpp"

StreamDeviceManager *sdm = nullptr;

static String device_name(const String &name) {
    auto part = name.split("\\\\");   // device\\port
    if (part.size() == 0) return String{};
    return part[0];
}

StreamDeviceManager::StreamDeviceManager(): space{}, id_count{1} { sdm = this; }

void StreamDeviceManager::regist(Stream *stream, String name) {
    if (!stream) return;

    const String device = device_name(name);
    if (device.empty()) return;

    for (auto &e : space)
        if (device_name(e.name) == device) return;   // 先到先得

    String stored = name;
    if (stored == device) stored += String{"\\\\"};

    const unsigned id = id_count++;
    space.append(Entry{stream, id, stored});
}

bool StreamDeviceManager::open(SDMHandle &win, String name) {
    const String device = device_name(name);
    if (device.empty()) return false;

    for (auto &e : space) {
        if (device_name(e.name) != device) continue;

        const unsigned handle = e.stream->open(name);
        if (!handle) return false;      // Stream 拒绝了

        win.stm_id = e.id;
        win.stm_handle = handle;
        return true;
    }
    return false;
}

void StreamDeviceManager::close(SDMHandle &win) {
    if (!win.stm_handle) return;

    for (auto &e : space) {
        if (e.id == win.stm_id) {
            e.stream->close(win.stm_handle);
            break;
        }
    }
    win.stm_handle = 0;
}

unsigned StreamDeviceManager::read(SDMHandle &win, void *buf, unsigned n) {
    if (!buf || n == 0 || !win.stm_handle) return 0;

    for (auto &e : space) {
        if (e.id != win.stm_id) continue;
        if (auto *stm = dynamic_cast<IStream *>(e.stream))
            return stm->get(buf, win.stm_handle, n);
        return 0;   // 不是输入流
    }
    return 0;
}

void StreamDeviceManager::regist(SDMHandle &win, TCB *t) {
    if (!t || !win.stm_handle) return;

    for (auto &e : space) {
        if (e.id != win.stm_id) continue;
        if (auto *is = dynamic_cast<IntStream *>(e.stream)) is->regist(t);
        return;
    }
}

void StreamDeviceManager::cancel(SDMHandle &win, TCB *t) {
    if (!t || !win.stm_handle) return;

    for (auto &e : space) {
        if (e.id != win.stm_id) continue;
        if (auto *is = dynamic_cast<IntStream *>(e.stream)) is->cancel(t);
        return;
    }
}

void SDMHandle::regist(TCB *t) {
    if (sdm) sdm->regist(*this, t);
}

void SDMHandle::cancel(TCB *t) {
    if (sdm) sdm->cancel(*this, t);
}
