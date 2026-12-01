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

void StreamDeviceManager::open(SDMHandle &win, String name) {
    const String device = device_name(name);
    if (device.empty()) return;

    for (auto &e : space) {
        if (device_name(e.name) == device) {
            win.stm_id = e.id;
            return;
        }
    }
}

unsigned StreamDeviceManager::read(SDMHandle &win, void *buf, unsigned n) {
    Stream *stream = nullptr;
    for (auto &e : space) {
        if (e.id == win.stm_id) stream = e.stream;
    }
    if (!stream) return 0;
    
    auto *out = static_cast<u8 *>(buf);
    unsigned got = 0;
    while (got < n) {
        u8 b = 0;
        (*stream) >> b;
        if (b == 0) break;
        out[got++] = b;
    }
    return got;
}
