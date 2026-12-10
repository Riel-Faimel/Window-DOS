#include "include.hpp"
#include "file.hpp"
#include "syscall.hpp"
#include "util.hpp"

namespace cc {

namespace {

void normalize(const char* in, char* out, unsigned cap) {
    char drive[3] = {0, 0, 0};
    const char* p = in;

    if (p[0] && p[1] == ':') {
        drive[0] = p[0];
        drive[1] = ':';
        p += 2;
    }

    char parts[16][24] = {};
    unsigned count = 0;

    while (*p) {
        while (*p == '\\' || *p == '/') ++p;
        if (!*p) break;

        char part[24];
        unsigned n = 0;
        while (*p && *p != '\\' && *p != '/' && n + 1 < sizeof part)
            part[n++] = *p++;
        part[n] = '\0';
        while (*p && *p != '\\' && *p != '/') ++p;

        if (!n || same(part, ".")) continue;
        if (same(part, "..")) { if (count) --count; continue; }
        if (count < 16) copy_name(parts[count++], sizeof parts[0], part);
    }

    unsigned used = 0;
    if (drive[0]) {
        out[used++] = drive[0];
        out[used++] = ':';
        out[used++] = '\\';
    }
    for (unsigned i = 0; i < count && used + 2 < cap; ++i) {
        for (unsigned k = 0; parts[i][k] && used + 1 < cap; ++k) out[used++] = parts[i][k];
        if (i + 1 < count && used + 1 < cap) out[used++] = '\\';
    }
    out[used] = '\0';
}

void dirname(const char* path, char* out, unsigned cap) {
    unsigned last = 0;
    unsigned end = 0;
    for (unsigned i = 0; path[i]; ++i) {
        if (path[i] == '\\' || path[i] == '/') last = i + 1;
        end = i + 1;
    }
    (void)end;

    unsigned n = 0;
    for (unsigned i = 0; i < last && n + 1 < cap; ++i) out[n++] = path[i];
    out[n] = '\0';
}

}

IncludeExpander::IncludeExpander(Diagnostics& diag): diag_(diag) {}

char IncludeExpander::files_[9][60000];

bool IncludeExpander::expand(const char* path, const char* text, unsigned length,
                             char* out, unsigned capacity, unsigned& out_length) {
    out_ = out;
    capacity_ = capacity;
    used_ = 0;
    seen_count_ = 0;

    mark_seen(path);
    if (!expand_file(path, text, length, 0)) return false;

    if (used_ >= capacity_) {
        diag_.error("preprocessed source too large");
        return false;
    }

    out_[used_] = '\0';
    out_length = used_;
    return true;
}

void IncludeExpander::append(const char* data, unsigned length) {
    if (used_ + length >= capacity_) {
        diag_.error("preprocessed source too large");
        return;
    }
    for (unsigned i = 0; i < length; ++i) out_[used_++] = data[i];
}

void IncludeExpander::append(char c) {
    if (used_ + 1 >= capacity_) {
        diag_.error("preprocessed source too large");
        return;
    }
    out_[used_++] = c;
}

bool IncludeExpander::seen(const char* path) const {
    for (unsigned i = 0; i < seen_count_; ++i)
        if (same(seen_[i], path)) return true;
    return false;
}

void IncludeExpander::mark_seen(const char* path) {
    if (seen_count_ >= 32) return;
    copy_name(seen_[seen_count_++], sizeof seen_[0], path);
}

bool IncludeExpander::read_file(const char* path, char* buffer,
                                unsigned capacity, unsigned& length) {
    redos::file f;
    if (!f.open(path)) return false;

    char info[256];
    const int total = f.list(info, sizeof info);
    if (total <= 0) { f.close(); return false; }

    const unsigned size = reinterpret_cast<const redos::cluster_entry*>(info)->size;
    if (size >= capacity) {
        f.close();
        diag_.error("included file too large", path);
        return false;
    }

    unsigned done = 0;
    while (done < size) {
        const int got = f.read(buffer + done, done, size - done);
        if (got <= 0) break;
        done += static_cast<unsigned>(got);
    }
    f.close();

    buffer[done] = '\0';
    length = done;
    return done == size;
}

bool IncludeExpander::directive(const char* from, const char* text,
                                unsigned length, unsigned depth) {
    unsigned i = 1;
    while (i < length && (text[i] == ' ' || text[i] == '\t')) ++i;

    char name[16];
    unsigned n = 0;
    while (i < length && ((text[i] >= 'a' && text[i] <= 'z') ||
                          (text[i] >= 'A' && text[i] <= 'Z'))) {
        if (n + 1 < sizeof name) name[n++] = text[i];
        ++i;
    }
    name[n] = '\0';

    if (!same(name, "include")) return true;   // ignore #pragma, #define, ...

    while (i < length && (text[i] == ' ' || text[i] == '\t')) ++i;
    if (i >= length) { diag_.error("malformed #include"); return false; }

    const char open = text[i];
    const char close = (open == '<') ? '>' : '"';
    if (open != '"' && open != '<') { diag_.error("malformed #include"); return false; }
    ++i;

    char include_name[96];
    unsigned k = 0;
    while (i < length && text[i] != close && k + 1 < sizeof include_name)
        include_name[k++] = text[i++];
    include_name[k] = '\0';

    char dir[96];
    dirname(from, dir, sizeof dir);

    const char* prefixes[] = {"", "B:\\INCLUDE\\", "B:\\SYSTEM\\INCLUDE\\"};
    char resolved[96];

    for (unsigned p = 0; p < 3; ++p) {
        char joined[192];
        unsigned u = 0;
        for (unsigned j = 0; prefixes[p][j] && u + 1 < sizeof joined; ++j)
            joined[u++] = prefixes[p][j];
        if (p == 0)
            for (unsigned j = 0; dir[j] && u + 1 < sizeof joined; ++j)
                joined[u++] = dir[j];
        for (unsigned j = 0; include_name[j] && u + 1 < sizeof joined; ++j)
            joined[u++] = include_name[j];
        joined[u] = '\0';

        normalize(joined, resolved, sizeof resolved);
        if (seen(resolved)) return true;

        unsigned length_in = 0;
        if (!read_file(resolved, files_[depth + 1], sizeof files_[0], length_in))
            continue;

        mark_seen(resolved);
        append('\n');
        return expand_file(resolved, files_[depth + 1], length_in, depth + 1);
    }

    diag_.error("include not found", include_name);
    return false;
}

bool IncludeExpander::expand_file(const char* path, const char* text,
                                  unsigned length, unsigned depth) {
    if (depth >= 8) {
        diag_.error("#include nested too deeply");
        return false;
    }

    unsigned i = 0;
    while (i < length && !diag_.failed()) {
        const unsigned start = i;
        while (i < length && text[i] != '\n') ++i;
        const unsigned end = i;
        if (i < length) ++i;

        unsigned p = start;
        while (p < end && (text[p] == ' ' || text[p] == '\t')) ++p;

        if (p < end && text[p] == '#') {
            if (!directive(path, text + p, end - p, depth)) return false;
            continue;
        }

        append(text + start, i - start);
    }

    return !diag_.failed();
}

}
