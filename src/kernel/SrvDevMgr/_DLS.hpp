#include "DLS.hpp"
#include <global/macro.hpp>
#include <stdio>
#include <WM/wm.hpp>

#define ClusterDeviceManagerDefination_OpenErrorCode_NotCloseHandler (unsigned)1
#define ClusterDeviceManagerDefination_OpenErrorCode_NoSuchDisk (unsigned)2

namespace {

bool same_path(const String &a, const String &b) {
    if (a.length() != b.length()) return false;

    const char *pa = a.c_str();
    const char *pb = b.c_str();

    for (unsigned i = 0; i < a.length(); ++i) {
        char ca = pa[i];
        char cb = pb[i];
        if (ca >= 'a' && ca <= 'z') ca = static_cast<char>(ca - 'a' + 'A');
        if (cb >= 'a' && cb <= 'z') cb = static_cast<char>(cb - 'a' + 'A');
        if (ca != cb) return false;
    }

    return true;
}

void FSInfoPrint(String letter) {
    kout << "[CDM] +server [" << letter << ":]\n";
}

}
