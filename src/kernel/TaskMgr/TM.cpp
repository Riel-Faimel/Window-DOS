#include "_TM.hpp"

TaskManager taskmgr;

void caller(size_t n, void *v) {
    void *start_point = *(void **)v;
    void *argv = *((void **)v + 1);
    asm volatile (
        "mov %0, %%eax\n"
        "mov %1, %%edx\n"
        "call *%2\n"
        "int $0x31\n" // process exit
        "int $0x32\n" // thread exit
        :
        : "r"(n), "r"(argv), "r"(start_point)
        : "eax", "edx", "memory"
    );
}

rtl::pair<TaskManager::MainLoader::ExceptionCode, void *> 
TaskManager::MainLoader::load(CDMHandle *win) {
    for (auto el : loader_l) {
        if (!el->parseloadable(win)) continue;

        try {
            el->load();
        } catch (const exception::MemDie &) {
            return {TaskManager::MainLoader::ExceptionCode::NoMemory, nullptr};
        } catch (int code) {
            kout << "[TM] <exception> FPL load failed: " << code << '\n';
            return {TaskManager::MainLoader::ExceptionCode::UnknowFormat, nullptr};
        }

        return {TaskManager::MainLoader::ExceptionCode::NoError, el->get_entry_point()};
    }
    return {TaskManager::MainLoader::ExceptionCode::UnknowFormat, nullptr};
}

void TaskManager::MainLoader::append(FormParserLoader *el) { loader_l.append(el); }

void TaskManager::append(FormParserLoader *fpl) { mainloader.append(fpl); }

namespace {
constexpr unsigned arg_window = 0x40000000;
constexpr unsigned arg_count_max = 8;
constexpr unsigned arg_text_max = 256;
}

FexecExceptionCode TaskManager::exec(String filepath, size_t argc, void *argv, PCB *parent) {
    char text[arg_text_max];
    unsigned at[arg_count_max];
    unsigned used = 0;
    unsigned count = 0;

    if (argv) {
        auto *const *args = reinterpret_cast<char *const *>(argv);
        for (; count < argc && count < arg_count_max; ++count) {
            const char *s = args[count];
            if (!s || used + 1 >= arg_text_max) break;
            at[count] = used;
            while (*s && used + 1 < arg_text_max) text[used++] = *s++;
            text[used++] = '\0';
        }
    }

    auto file = window_manager.cdm_open(filepath);
    if (!file) return FexecExceptionCode::OpenFileFailed;

    imagememorymanager.back();

    auto ms = imagememorymanager.alloc(mem::MemSpace::root(), mem::ProtectMod::higher);
    if (!ms.local()) {
        window_manager.close(file);
        return FexecExceptionCode::NoMemory;
    }

    void *block = nullptr;
    if (count) {
        try {
            block = memorymanager.alloc(ms, count * 4u + used,
                                        {.want = arg_window, .ring = 3, .write = 1});
        } catch (const exception::MemDie &) {
            window_manager.close(file);
            imagememorymanager.dlloc(ms);
            return FexecExceptionCode::NoMemory;
        }
    }

    if (!imagememorymanager.enter(ms)) {
        window_manager.close(file);
        imagememorymanager.dlloc(ms);
        return FexecExceptionCode::NoMemory;
    }

    if (block) {
        auto **slot = static_cast<char **>(block);
        char *base = static_cast<char *>(block) + count * 4u;
        for (unsigned i = 0; i < count; ++i) slot[i] = base + at[i];
        __builtin_memcpy(base, text, used);
    }

    auto [err, entry_point] = mainloader.load(file);
    imagememorymanager.back();

    // The image is in memory now; the file handle is no longer needed.
    window_manager.close(file);
    if (err != MainLoader::ExceptionCode::NoError) {
        imagememorymanager.dlloc(ms);
        return FexecExceptionCode::NoExecutable;
    }

    TCB *tcb = Multi_Channel_executor.run(
        (void (*)(size_t, void *))entry_point,
        block ? count : 0, block, ms, 1, 3
    );
    PCB *pcb = pcb_l.space_append();
    new (pcb) PCB{filepath, ms, tcb, {}};
    tcb->pcb = pcb;

    pcb->parent = parent;
    if (parent) parent->child.append(pcb);

    return FexecExceptionCode::NoException;
}