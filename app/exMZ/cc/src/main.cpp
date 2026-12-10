#include <stddef.h>

#include "start.hpp"
#include "syscall.hpp"
#include "file.hpp"
#include "out.hpp"

#include "arena.hpp"
#include "diagnostics.hpp"
#include "emitter.hpp"
#include "exmz.hpp"
#include "gen.hpp"
#include "include.hpp"
#include "parser.hpp"

/* No heap in a freestanding program; the arena owns everything.  These
 * stubs only satisfy the deleting destructors the compiler emits for
 * virtual destructors. */
void* operator new(size_t) noexcept { return nullptr; }
void operator delete(void*) noexcept {}
void operator delete(void*, size_t) noexcept {}

namespace {

using redos::cout;

constexpr unsigned max_source = 60000;
constexpr unsigned max_code = 60000;
constexpr unsigned max_arena = 512 * 1024;
constexpr unsigned max_expanded = 120000;

char source_buffer[max_source + 1];
char expanded_buffer[max_expanded];
unsigned char code_buffer[max_code];
unsigned char arena_buffer[max_arena];

bool read_source(const char* path, unsigned& size, cc::Diagnostics& diag) {
    redos::file f;
    if (!f.open(path)) {
        diag.error("cannot open source");
        return false;
    }

    char buf[256];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) {
        f.close();
        diag.error("source is not a file");
        return false;
    }

    size = reinterpret_cast<const redos::cluster_entry*>(buf)->size;
    if (size > max_source) {
        f.close();
        diag.error("source too large");
        return false;
    }

    unsigned done = 0;
    while (done < size) {
        const int got = f.read(source_buffer + done, done, size - done);
        if (got <= 0) break;
        done += static_cast<unsigned>(got);
    }
    f.close();

    if (done != size) {
        diag.error("short read on source");
        return false;
    }

    source_buffer[size] = '\0';
    return true;
}

}

int main(unsigned argc, char** argv) {
    if (argc < 2 || !argv || !argv[0] || !argv[1]) {
        cout << "usage: cc SOURCE.C OUTPUT.EXE\n";
        return 1;
    }

    cc::Diagnostics diag;
    unsigned source_size = 0;
    if (!read_source(argv[0], source_size, diag)) return 1;

    static cc::IncludeExpander expander(diag);
    unsigned expanded_size = 0;
    if (!expander.expand(argv[0], source_buffer, source_size,
                         expanded_buffer, sizeof expanded_buffer, expanded_size))
        return 1;

    cc::Arena arena(arena_buffer, max_arena);
    static cc::Parser parser(expanded_buffer, arena, diag);
    parser.parse();
    if (diag.failed()) return 1;

    static cc::Emitter emitter(code_buffer, max_code);
    static cc::Gen gen(emitter, diag, parser.symbols());
    gen.program();
    if (diag.failed()) return 1;

    if (!gen.finish()) return 1;

    if (!cc::ExmzImage::write(argv[1], code_buffer, emitter.len(),
                              parser.symbols().global_size(), diag))
        return 1;

    cout << "[cc] " << emitter.len() << " bytes code, "
         << parser.symbols().global_size() << " bytes bss -> "
         << argv[1] << '\n';
    return 0;
}
