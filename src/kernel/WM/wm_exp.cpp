#include "_wm.hpp"
#include <SrvDevMgr/SDM.hpp>
#include <SrvDevMgr/DLS.hpp>

WindowManager *window_manager = nullptr;

WinHandle::WinHandle(): id_{nullptr} {}

WinHandle::~WinHandle() {
    if (window_manager && id_)
        window_manager->remove(id_);
}

WindowManager::WindowManager(): handles{}, strategies{} { window_manager = this; }

void *WindowManager::append(WinHandle *win) {
    if (!win) return nullptr;

    void *node = handles.append_node(win);
    win->id_ = node;
    return node;
}

WinHandle *WindowManager::lookup(void *id) {
    if (!id) return nullptr;

    auto *node = static_cast<rtl::list<WinHandle *>::Node *>(id);
    return *node->data();
}

void WindowManager::remove(void *id) {
    if (!id) return;

    auto *node = static_cast<rtl::list<WinHandle *>::Node *>(id);
    handles.remove_node(node);
}

SDMHandle *WindowManager::sdm_open(String name) {
    if (!sdm) return nullptr;

    auto *h = new SDMHandle{};
    sdm->open(*h, name);
    if (!h->stm_id) {
        delete h;
        return nullptr;
    }

    append(h);
    return h;
}

void WindowManager::close(SDMHandle *h) {
    if (!h) return;

    void *id = h->id_;
    h->id_ = nullptr;
    remove(id);
    delete h;
}

CDMHandle *WindowManager::cdm_open(String path) {
    if (!driverletterspace) return nullptr;

    auto *h = new CDMHandle{0, 0};
    const unsigned result = driverletterspace->open(h, path);
    if (result != 0) {
        delete h;
        return nullptr;
    }

    append(h);
    return h;
}

void WindowManager::close(CDMHandle *h) {
    if (!h) return;

    void *id = h->id_;
    h->id_ = nullptr;
    remove(id);
    delete h;
}

void WindowManager::close(WinHandle *h) {
    if (!h) return;

    void *id = h->id_;
    h->id_ = nullptr;
    remove(id);
    delete h;
}

bool WindowManager::append(SyscallHandler *strategy, unsigned vector) {
    if (!strategy) return false;

    strategies.append(SyscallEntry{strategy, vector});
    interrupt_distributor.reg_int(strategy->handler(), vector);
    return true;
}
