#include "start.hpp"
#include "re.hpp"
#include "out.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "line.hpp"

namespace {

using redos::cout;

char cmd_line[128];

char drive[3] = {'B', ':', '\0'};
char cwd[64] = "";
char env_path[64] = "\\system\\";

redos::pipe kbd;

bool is(const char *line, const char *word) {
    while (*word) {
        if (*line != *word) return false;
        ++line;
        ++word;
    }
    return *line == '\0' || *line == ' ';
}

const char *arg(const char *line) {
    while (*line && *line != ' ') ++line;
    while (*line == ' ') ++line;
    return line;
}

bool has_letter_colon(const char *s) {
    return s[0] != '\0' && s[1] == ':' &&
           ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z'));
}

void normalize(const char *in, char *out, unsigned cap) {
    unsigned used = 0;
    unsigned start = 0;

    for (unsigned i = 0;; ++i) {
        if (in[i] == '\0' || in[i] == '\\') {
            const unsigned len = i - start;

            if (len == 0) {
            } else if (len == 1 && in[start] == '.') {
            } else if (len == 2 && in[start] == '.' && in[start + 1] == '.') {
                while (used && out[used - 1] != '\\') --used;
                if (used) --used;
            } else {
                if (used && used + 1 < cap) out[used++] = '\\';
                for (unsigned k = 0; k < len && used + 1 < cap; ++k)
                    out[used++] = in[start + k];
            }

            if (in[i] == '\0') break;
            start = i + 1;
        }
    }

    out[used] = '\0';
}

void make_path(const char *name, char *out, unsigned cap, char *rel = nullptr, unsigned relcap = 0) {
    char letter = drive[0];
    const char *rest = name;

    if (has_letter_colon(name)) {
        letter = name[0];
        if (letter >= 'a' && letter <= 'z') letter = static_cast<char>(letter - 'a' + 'A');
        rest = name + 2;
    }

    char raw[96];
    unsigned n = 0;
    if (*rest != '\\') {
        for (unsigned i = 0; cwd[i] && n + 1 < sizeof raw; ++i) raw[n++] = cwd[i];
        if (n && n + 1 < sizeof raw) raw[n++] = '\\';
    }
    while (*rest && n + 1 < sizeof raw) raw[n++] = *rest++;
    raw[n] = '\0';

    char norm[96];
    normalize(raw, norm, sizeof norm);

    out[0] = letter;
    out[1] = ':';
    out[2] = '\\';

    unsigned i = 0;
    while (norm[i] && i + 4 < cap) { out[i + 3] = norm[i]; ++i; }
    out[i + 3] = '\0';

    if (rel) {
        unsigned k = 0;
        while (norm[k] && k + 1 < relcap) { rel[k] = norm[k]; ++k; }
        rel[k] = '\0';
    }
}

bool exists(const char *path) {
    redos::file f;
    return f.open(path);
}

bool try_resolve(const char *raw, char *out, unsigned cap) {
    char full[96];
    make_path(raw, full, sizeof full);
    if (!exists(full)) return false;

    unsigned k = 0;
    while (full[k] && k + 1 < cap) { out[k] = full[k]; ++k; }
    out[k] = '\0';
    return true;
}

bool resolve_name(const char *name, char *out, unsigned cap) {
    static const char *const ext[] = {"", ".COM", ".EXE"};
    const bool explicit_path = has_letter_colon(name) || name[0] == '\\' || name[0] == '.';

    // 当前目录（显式路径也在这里按原样解析）
    for (unsigned e = 0; e < 3; ++e) {
        char raw[96];
        unsigned n = 0;
        for (unsigned i = 0; name[i] && n + 1 < sizeof raw; ++i) raw[n++] = name[i];
        for (unsigned i = 0; ext[e][i] && n + 1 < sizeof raw; ++i) raw[n++] = ext[e][i];
        raw[n] = '\0';
        if (try_resolve(raw, out, cap)) return true;
    }

    if (explicit_path) return false;

    // env_path
    for (unsigned e = 0; e < 3; ++e) {
        char raw[96];
        unsigned n = 0;
        for (unsigned i = 0; env_path[i] && n + 1 < sizeof raw; ++i) raw[n++] = env_path[i];
        for (unsigned i = 0; name[i] && n + 1 < sizeof raw; ++i) raw[n++] = name[i];
        for (unsigned i = 0; ext[e][i] && n + 1 < sizeof raw; ++i) raw[n++] = ext[e][i];
        raw[n] = '\0';
        if (try_resolve(raw, out, cap)) return true;
    }

    return false;
}

void print_help() {
    cout << "--------------------------------------------------------------\n"
            " cd [PATH]     change the current directory\n"
            " dir [PATH]    list a directory\n"
            " md DIR        create a directory\n"
            " rd DIR        remove an empty directory\n"
            " del FILE      remove a file\n"
            " read [-x] F   read a file, one page at a time (default text)\n"
            " edit [-x] F   edit a file; -x works on bytes in hex\n"
            " NAME          run NAME, NAME.COM or NAME.EXE from the path\n"
            " B:            switch the current cluster\n"
            " help          this text\n"
            " exit          terminate this thread\n"
            "--------------------------------------------------------------\n";
}

void do_dir(const char *line) {
    const char *p = arg(line);

    char path[96];
    make_path(p, path, sizeof path);

    redos::file f;
    if (!f.open(path)) {
        cout << "[dir] open failed: '" << path << "'\n";
        return;
    }

    char buf[1024];
    const int total = f.list(buf, sizeof buf);
    if (total < 0) { cout << "[dir] list failed\n"; f.close(); return; }
    if (total == 0) { cout << "[dir] " << path << "  (empty)\n"; f.close(); return; }

    cout << "[dir] " << path << '\n';

    const char *at = buf;
    const char *end = buf + sizeof buf;
    int shown = 0;

    for (int i = 0; i < total; ++i) {
        if (at + sizeof(redos::cluster_entry) > end) break;
        const auto *e = reinterpret_cast<const redos::cluster_entry *>(at);

        char name[64];
        unsigned n = e->name_len;
        if (n > sizeof name - 1) n = sizeof name - 1;
        for (unsigned k = 0; k < n; ++k) name[k] = (*e)[k];
        name[n] = '\0';

        if (!(i == 0 && (e->attr & redos::attr_directory))) {
            if (e->attr & redos::attr_directory) cout << "  <DIR>           " << name << '\n';
            else cout << "  " << e->size << "  " << name << '\n';
        }

        ++shown;
        at = reinterpret_cast<const char *>(e->next());
    }

    if (shown < total) cout << "  ... " << total << " entries total\n";

    f.close();
}

void do_cd(const char *line) {
    const char *p = arg(line);
    if (!*p) { cout << drive << "\\" << cwd << '\n'; return; }

    char path[96];
    char rel[64];
    make_path(p, path, sizeof path, rel, sizeof rel);

    redos::file f;
    if (!f.open(path)) {
        cout << "[cd] not found: '" << path << "'\n";
        return;
    }

    char buf[256];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) { cout << "[cd] list failed\n"; f.close(); return; }

    const auto *self = reinterpret_cast<const redos::cluster_entry *>(buf);
    if (!(self->attr & redos::attr_directory)) {
        cout << "[cd] not a directory: '" << path << "'\n";
        f.close();
        return;
    }

    unsigned i = 0;
    for (; rel[i] && i + 1 < sizeof cwd; ++i) cwd[i] = rel[i];
    cwd[i] = '\0';

    cout << drive << "\\" << cwd << '\n';
    f.close();
}

void end_tool(const char *line, const char *tool) {
    const char *p = arg(line);
    bool hex_mode = false;

    while (*p == '-' && (p[1] == 'x' || p[1] == 't')) {
        hex_mode = (p[1] == 'x');
        p += 2;
        while (*p == ' ') ++p;
    }

    if (!*p) { cout << "usage: " << tool << " [-x|-t] FILE\n"; return; }

    char path[96];
    make_path(p, path, sizeof path);

    const char *argv[2];
    unsigned argc = 0;
    if (hex_mode) argv[argc++] = "-x";
    argv[argc++] = path;

    char tool_path[96];
    if (!resolve_name(tool, tool_path, sizeof tool_path)) {
        cout << "[run] not found: '" << tool << "'\n";
        return;
    }

    if (redos::exec(tool_path, argc, static_cast<const void *>(argv)) < 0) {
        cout << "[run] failed: '" << tool_path << "'\n";
        return;
    }

    redos::wait();
}

void do_read(const char *line) { end_tool(line, "read"); }
void do_edit(const char *line) { end_tool(line, "edit"); }

bool is_drive_command(const char *line) {
    return line[0] != '\0' && line[1] == ':' && line[2] == '\0' &&
           ((line[0] >= 'A' && line[0] <= 'Z') || (line[0] >= 'a' && line[0] <= 'z'));
}

void switch_drive(const char *line) {
    char letter = line[0];
    if (letter >= 'a' && letter <= 'z') letter = static_cast<char>(letter - 'a' + 'A');
    drive[0] = letter;
    cout << "[cluster] now " << drive << '\n';
}

void do_md(const char *line) {
    const char *p = arg(line);
    if (!*p) { cout << "usage: md DIR\n"; return; }

    char path[96];
    make_path(p, path, sizeof path);

    if (redos::cluster_create(path, redos::attr_directory) < 0) {
        cout << "[md] failed: '" << path << "'\n";
        return;
    }

    cout << "[md] created '" << path << "'\n";
}

void do_rd(const char *line) {
    const char *p = arg(line);
    if (!*p) { cout << "usage: rd DIR\n"; return; }

    char path[96];
    make_path(p, path, sizeof path);

    if (redos::cluster_delete(path) < 0) {
        cout << "[rd] failed: '" << path << "'\n";
        return;
    }

    cout << "[rd] removed '" << path << "'\n";
}

void do_del(const char *line) {
    const char *p = arg(line);
    if (!*p) { cout << "usage: del FILE\n"; return; }

    char path[96];
    make_path(p, path, sizeof path);

    if (redos::cluster_delete(path) < 0) {
        cout << "[del] failed: '" << path << "'\n";
        return;
    }

    cout << "[del] removed '" << path << "'\n";
}

void execute(const char *line) {
    while (*line == ' ') ++line;
    if (*line == '\0') return;

    if (is_drive_command(line)) { switch_drive(line); return; }

    if (is(line, "help"))   { print_help(); return; }
    if (is(line, "exit"))   { cout << "bye.\n"; redos::exit(); }
    if (is(line, "cd"))     { do_cd(line); return; }
    if (is(line, "md"))     { do_md(line); return; }
    if (is(line, "rd"))     { do_rd(line); return; }
    if (is(line, "del"))    { do_del(line); return; }
    if (is(line, "dir"))    { do_dir(line); return; }
    if (is(line, "read"))   { do_read(line); return; }
    if (is(line, "edit"))   { do_edit(line); return; }

    char name[64];
    unsigned n = 0;
    while (*line && *line != ' ' && n + 1 < sizeof name) name[n++] = *line++;
    name[n] = '\0';

    char path[96];
    if (resolve_name(name, path, sizeof path)) {
        if (redos::exec(path) < 0) {
            cout << "[run] failed: '" << path << "'\n";
            return;
        }
        redos::wait();
        return;
    }

    cout << "unknown command: '" << name << "' - type 'help'\n";
}

}

int main(unsigned, char **) {
    cout << "\n=== renew-DOS shell v2 (ring 3) ===\n";

    if (!kbd.open("kbd")) {
        cout << "[fatal] open(\"kbd\") failed\n";
        redos::exit();
    }

    while(1) {
        cout << drive << "\\" << cwd << "> ";

        redos::read_line(kbd, cmd_line, sizeof cmd_line);

        execute(cmd_line);
    }
}
