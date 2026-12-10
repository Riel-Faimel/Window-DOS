#include "_wm.hpp"

WindowManager window_manager;

WinHandle::WinHandle(): id_{nullptr} {}

WinHandle::~WinHandle() {
    if (id_) window_manager.remove(id_);
}

WindowManager::WindowManager(): handles{}, strategies{} {}

void *WindowManager::append(WinHandle *win) {
    if (!win) return nullptr;

    void *node = handles.append_node(win);
    win->id_ = node;
    return node;
}

WinHandle *WindowManager::lookup(void *id) {
    if (!id) return nullptr;

    auto *node = static_cast<rtl::list<WinHandle *>::Node *>(id);

    for (auto it = handles.begin(); it != handles.end(); ++it)
        if (it.node() == node) return *node->data();

    return nullptr;
}

void WindowManager::remove(void *id) {
    if (!id) return;

    auto *node = static_cast<rtl::list<WinHandle *>::Node *>(id);
    handles.remove_node(node);
}

SDMHandle *WindowManager::sdm_open(String name) {
    auto *h = new SDMHandle{};
    if (!sdm.open(*h, name)) {
        delete h;
        return nullptr;
    }

    append(h);
    return h;
}

void WindowManager::close(SDMHandle *h) {
    if (!h) return;
    sdm.close(*h);
    void *id = h->id_;
    h->id_ = nullptr;
    remove(id);
    delete h;
}

CDMHandle *WindowManager::cdm_open(String path) {

    auto *h = new CDMHandle{0, 0};

    class Pending {
        CDMHandle *p;
        bool committed = false;
    public:
        explicit Pending(CDMHandle *v) : p{v} {}
        ~Pending() { if (!committed) delete p; }
        void commit() { committed = true; }
    } pending{h};

    const unsigned result = driverletterspace.open(h, path);
    if (result != 0) return nullptr;

    pending.commit();
    append(h);
    return h;
}

void WindowManager::close(CDMHandle *h) {
    if (!h) return;

    // 先关文件系统的句柄，再摘链表，否则每次 open 都会泄漏一个 FS 句柄
    driverletterspace.close(h);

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

SyscallHandler *WindowManager::strategy_for(unsigned vector) {
    for (auto &entry : strategies) {
        if (entry.vector == vector) return entry.strategy;
    }
    return nullptr;
}
