#include "start.hpp"
#include "syscall.hpp"
#include "out.hpp"
#include "file.hpp"
#include "pipe.hpp"
#include "line.hpp"

namespace {

using redos::cout;

char cmd_line[160];

char drive[3] = {'B', ':', '\0'};
char cwd[64] = "";

struct drive_cwd {
    char letter;
    char path[64];
};

drive_cwd drive_cwds[4] = {
    {'B', ""}, {'A', ""}, {'C', ""}, {'D', ""},
};

struct env_var {
    char name[16];
    char value[64];
};

constexpr unsigned env_count = 8;
env_var envs[env_count];
unsigned env_used = 0;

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

char upper(char c) {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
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
        letter = upper(name[0]);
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

/* ---- environment ---------------------------------------------------- */

env_var *env_find(const char *name) {
    for (unsigned i = 0; i < env_used; ++i) {
        unsigned k = 0;
        while (envs[i].name[k] && name[k] && envs[i].name[k] == upper(name[k])) ++k;
        if (envs[i].name[k] == '\0' && name[k] == '\0') return &envs[i];
    }
    return nullptr;
}

const char *env_get(const char *name) {
    const env_var *v = env_find(name);
    return v ? v->value : nullptr;
}

bool env_set(const char *name, const char *value) {
    char key[16];
    unsigned n = 0;
    for (unsigned i = 0; name[i] && n + 1 < sizeof key; ++i) key[n++] = upper(name[i]);
    key[n] = '\0';
    if (!n) return false;

    env_var *v = env_find(key);
    if (!v) {
        if (env_used >= env_count) return false;
        v = &envs[env_used++];
        for (unsigned i = 0; i <= n; ++i) v->name[i] = key[i];
    }

    for (unsigned i = 0; i + 1 < sizeof v->value; ++i) {
        v->value[i] = value[i];
        if (!value[i]) return true;
    }
    v->value[sizeof v->value - 1] = '\0';
    return true;
}

void env_unset(const char *name) {
    env_var *v = env_find(name);
    if (!v) return;

    const unsigned index = static_cast<unsigned>(v - envs);
    for (unsigned i = index; i + 1 < env_used; ++i) envs[i] = envs[i + 1];
    --env_used;
}

void expand_env(const char *in, char *out, unsigned cap) {
    unsigned o = 0;

    for (unsigned i = 0; in[i] && o + 1 < cap; ) {
        if (in[i] == '%') {
            unsigned j = i + 1;
            char name[16];
            unsigned n = 0;
            while (in[j] && in[j] != '%' && n + 1 < sizeof name) name[n++] = in[j++];
            name[n] = '\0';

            if (in[j] == '%') {
                const char *value = env_get(name);
                if (value) {
                    for (unsigned k = 0; value[k] && o + 1 < cap; ++k) out[o++] = value[k];
                    i = j + 1;
                    continue;
                }
            }
        }

        out[o++] = in[i++];
    }

    out[o] = '\0';
}

/* ---- search path ---------------------------------------------------- */

bool search_path(const char *name, char *out, unsigned cap) {
    const char *path = env_get("PATH");
    if (!path || !*path) return false;

    static const char *const ext[] = {"", ".COM", ".EXE"};
    const char *at = path;

    while (*at) {
        while (*at == ' ' || *at == '\t') ++at;
        if (!*at) break;

        const char *end = at;
        while (*end && *end != ';') ++end;

        unsigned dir_len = static_cast<unsigned>(end - at);
        while (dir_len && (at[dir_len - 1] == ' ' || at[dir_len - 1] == '\t'))
            --dir_len;
        if (dir_len) {
            for (unsigned e = 0; e < 3; ++e) {
                char raw[96];
                unsigned k = 0;

                for (unsigned i = 0; i < dir_len && k + 1 < sizeof raw; ++i)
                    raw[k++] = at[i];
                if (k && raw[k - 1] != '\\' && k + 1 < sizeof raw) raw[k++] = '\\';
                for (unsigned i = 0; name[i] && k + 1 < sizeof raw; ++i)
                    raw[k++] = name[i];
                for (unsigned i = 0; ext[e][i] && k + 1 < sizeof raw; ++i)
                    raw[k++] = ext[e][i];
                raw[k] = '\0';

                if (try_resolve(raw, out, cap)) return true;
            }
        }

        at = *end ? end + 1 : end;
    }

    return false;
}

bool resolve_name(const char *name, char *out, unsigned cap) {
    static const char *const ext[] = {"", ".COM", ".EXE"};
    const bool explicit_path = has_letter_colon(name) || name[0] == '\\' || name[0] == '.';

    for (unsigned e = 0; e < 3; ++e) {
        char raw[96];
        unsigned n = 0;
        for (unsigned i = 0; name[i] && n + 1 < sizeof raw; ++i) raw[n++] = name[i];
        for (unsigned i = 0; ext[e][i] && n + 1 < sizeof raw; ++i) raw[n++] = ext[e][i];
        raw[n] = '\0';
        if (try_resolve(raw, out, cap)) return true;
    }

    if (explicit_path) return false;
    return search_path(name, out, cap);
}

/* ---- persistent environment ----------------------------------------- */

const char *env_file = "B:\\SYSTEM\\ENV.DAT";

bool save_env() {
    redos::cluster_delete(env_file);
    if (redos::cluster_create(env_file, 0) != 0) return false;

    redos::file f;
    if (!f.open(env_file)) return false;

    unsigned offset = 0;
    for (unsigned i = 0; i < env_used; ++i) {
        char line[96];
        unsigned n = 0;

        for (unsigned k = 0; envs[i].name[k] && n + 1 < sizeof line; ++k)
            line[n++] = envs[i].name[k];
        if (n + 1 < sizeof line) line[n++] = '=';
        for (unsigned k = 0; envs[i].value[k] && n + 1 < sizeof line; ++k)
            line[n++] = envs[i].value[k];
        line[n++] = '\n';

        if (f.write(line, offset, n) != static_cast<int>(n)) {
            f.close();
            return false;
        }
        offset += n;
    }

    f.close();
    return true;
}

void load_env() {
    redos::file f;
    if (!f.open(env_file)) return;

    char buf[256];
    const int total = f.list(buf, sizeof buf);
    if (total <= 0) { f.close(); return; }

    unsigned size = reinterpret_cast<const redos::cluster_entry *>(buf)->size;
    if (size > 2000) size = 2000;

    static char text[2001];
    unsigned done = 0;
    while (done < size) {
        const int got = f.read(text + done, done, size - done);
        if (got <= 0) break;
        done += static_cast<unsigned>(got);
    }
    text[done] = '\0';
    f.close();

    const char *p = text;
    while (*p) {
        const char *end = p;
        while (*end && *end != '\n') ++end;

        unsigned len = static_cast<unsigned>(end - p);
        while (len && (p[len - 1] == '\r' || p[len - 1] == ' ')) --len;

        if (len && p[0] != '#') {
            unsigned eq = 0;
            while (eq < len && p[eq] != '=') ++eq;

            if (eq < len) {
                char name[16];
                unsigned n = 0;
                for (unsigned i = 0; i < eq && n + 1 < sizeof name; ++i)
                    if (p[i] != ' ') name[n++] = p[i];
                name[n] = '\0';

                unsigned start = eq + 1;
                while (start < len && p[start] == ' ') ++start;

                char value[64];
                unsigned v = 0;
                for (unsigned i = start; i < len && v + 1 < sizeof value; ++i)
                    value[v++] = p[i];
                value[v] = '\0';

                if (n) env_set(name, value);
            }
        }

        p = *end ? end + 1 : end;
    }
}

/* ---- commands ------------------------------------------------------- */

void print_help() {
    cout << "--------------------------------------------------------------\n"
            " cd [PATH]      change the current directory\n"
            " dir [PATH]     list a directory\n"
            " create [-f|-d] NAME  create a file (-f, default) or directory (-d)\n"
            " del [-f|-d] NAME     delete a file (-f, default) or empty directory (-d)\n"
            " read [-x] F    read a file full screen (default text)\n"
            " edit [-x] F    edit a file with a cursor; -x edits bytes\n"
            " set [N=V]      show, set or clear an environment variable\n"
            " path [DIRS]    show or set the search path (;-separated)\n"
            " NAME           run NAME, NAME.COM or NAME.EXE from the path\n"
            " B:             switch the current cluster\n"
            " help           this text\n"
            " exit           terminate this thread\n"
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

char *cwd_slot(char letter) {
    for (unsigned i = 0; i < 4; ++i)
        if (drive_cwds[i].letter == letter) return drive_cwds[i].path;
    return drive_cwds[0].path;
}

void switch_drive(char letter) {
    letter = upper(letter);
    if (letter == drive[0]) {
        cout << "[cluster] now " << drive << '\n';
        return;
    }

    char *old = cwd_slot(drive[0]);
    unsigned i = 0;
    for (; cwd[i] && i + 1 < sizeof drive_cwds[0].path; ++i) old[i] = cwd[i];
    old[i] = '\0';

    drive[0] = letter;

    char *now = cwd_slot(letter);
    for (i = 0; now[i] && i + 1 < sizeof cwd; ++i) cwd[i] = now[i];
    cwd[i] = '\0';

    cout << "[cluster] now " << drive << '\n';
}

void do_cd(const char *line) {
    const char *p = arg(line);
    if (!*p) { cout << drive << "\\" << cwd << '\n'; return; }

    if (has_letter_colon(p)) {
        if (p[2] == '\0') { switch_drive(p[0]); return; }
        if (upper(p[0]) != drive[0]) switch_drive(p[0]);
    }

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

    char *slot = cwd_slot(drive[0]);
    for (i = 0; cwd[i] && i + 1 < sizeof drive_cwds[0].path; ++i) slot[i] = cwd[i];
    slot[i] = '\0';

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

enum entry_type { entry_missing = 0, entry_file = 1, entry_dir = 2 };

int entry_kind(const char *path) {
    redos::file f;
    if (!f.open(path)) return entry_missing;

    char buf[256];
    const int total = f.list(buf, sizeof buf);
    f.close();
    if (total <= 0) return entry_missing;

    const auto *e = reinterpret_cast<const redos::cluster_entry *>(buf);
    return (e->attr & redos::attr_directory) ? entry_dir : entry_file;
}

void parent_of(const char *path, char *out, unsigned cap) {
    unsigned last = 0;
    for (unsigned i = 0; path[i]; ++i)
        if (path[i] == '\\') last = i;

    unsigned n = 0;
    if (last <= 2) {
        for (; n < 2 && path[n] && n + 1 < cap; ++n) out[n] = path[n];
        if (n + 1 < cap) out[n++] = '\\';
    } else {
        for (unsigned i = 0; i < last && n + 1 < cap; ++i) out[n++] = path[i];
    }
    out[n] = '\0';
}

bool parse_kind(const char *&p, bool &want_dir) {
    want_dir = false;
    while (*p == '-') {
        if (p[1] == 'd') want_dir = true;
        else if (p[1] == 'f') want_dir = false;
        else return false;
        p += 2;
        while (*p == ' ') ++p;
    }
    return true;
}

void do_create(const char *line) {
    const char *p = arg(line);
    bool want_dir = false;

    if (!parse_kind(p, want_dir) || !*p) {
        cout << "usage: create [-f|-d] NAME\n";
        return;
    }

    char path[96];
    make_path(p, path, sizeof path);

    const int kind = entry_kind(path);
    if (kind != entry_missing) {
        cout << "[create] already exists ("
             << (kind == entry_dir ? "directory" : "file")
             << "): '" << path << "'\n";
        return;
    }

    if (redos::cluster_create(path, want_dir ? redos::attr_directory : 0) == 0) {
        cout << "[create] " << (want_dir ? "directory" : "file")
             << " '" << path << "'\n";
        return;
    }

    char parent[96];
    parent_of(path, parent, sizeof parent);
    const int parent_kind = entry_kind(parent);

    if (parent_kind == entry_missing)
        cout << "[create] parent not found: '" << parent << "'\n";
    else if (parent_kind == entry_file)
        cout << "[create] parent is a file: '" << parent << "'\n";
    else
        cout << "[create] failed: '" << path << "' (8.3 name? disk full?)\n";
}

void do_delete(const char *line) {
    const char *p = arg(line);
    bool want_dir = false;

    if (!parse_kind(p, want_dir) || !*p) {
        cout << "usage: del [-f|-d] NAME\n";
        return;
    }

    char path[96];
    make_path(p, path, sizeof path);

    const int kind = entry_kind(path);
    if (kind == entry_missing) {
        cout << "[del] not found: '" << path << "'\n";
        return;
    }
    if (want_dir && kind == entry_file) {
        cout << "[del] not a directory: '" << path << "'\n";
        return;
    }
    if (!want_dir && kind == entry_dir) {
        cout << "[del] is a directory, use del -d: '" << path << "'\n";
        return;
    }

    if (redos::cluster_delete(path) == 0) {
        cout << "[del] removed "
             << (want_dir ? "directory" : "file") << " '" << path << "'\n";
        return;
    }

    if (want_dir)
        cout << "[del] failed: '" << path << "' (directory not empty?)\n";
    else
        cout << "[del] failed: '" << path << "' (read-only?)\n";
}

void do_set(const char *line) {
    const char *p = arg(line);
    if (!*p) {
        for (unsigned i = 0; i < env_used; ++i)
            cout << envs[i].name << "=" << envs[i].value << '\n';
        return;
    }

    const char *eq = p;
    while (*eq && *eq != '=') ++eq;
    if (!*eq) {
        char name[16];
        unsigned n = 0;
        while (*p == ' ') ++p;
        while (*p && *p != ' ' && n + 1 < sizeof name) name[n++] = *p++;
        name[n] = '\0';

        const env_var *v = env_find(name);
        if (v) cout << v->name << "=" << v->value << '\n';
        else cout << "[set] " << name << " is not set\n";
        return;
    }

    char name[16];
    unsigned n = 0;
    while (p < eq && n + 1 < sizeof name) {
        if (*p != ' ') name[n++] = *p;
        ++p;
    }
    name[n] = '\0';

    const char *value = eq + 1;
    while (*value == ' ') ++value;

    if (!*value) {
        env_unset(name);
        if (!save_env()) cout << "[set] cannot write ENV.DAT\n";
        return;
    }

    if (!env_set(name, value)) cout << "[set] table full\n";
    else if (!save_env()) cout << "[set] cannot write ENV.DAT\n";
}

void do_path(const char *line) {
    const char *p = arg(line);
    if (!*p) {
        const char *path = env_get("PATH");
        cout << "PATH=" << (path ? path : "") << '\n';
        return;
    }

    if (!env_set("PATH", p)) cout << "[path] table full\n";
    else if (!save_env()) cout << "[path] cannot write ENV.DAT\n";
}

void execute(const char *raw) {
    char expanded[160];
    expand_env(raw, expanded, sizeof expanded);
    const char *line = expanded;

    while (*line == ' ') ++line;
    if (*line == '\0') return;

    if (is_drive_command(line)) { switch_drive(line[0]); return; }

    if (is(line, "help"))   { print_help(); return; }
    if (is(line, "exit"))   { cout << "bye.\n"; redos::exit(); }
    if (is(line, "cd"))     { do_cd(line); return; }
    if (is(line, "create")) { do_create(line); return; }
    if (is(line, "del"))    { do_delete(line); return; }
    if (is(line, "dir"))    { do_dir(line); return; }
    if (is(line, "read"))   { do_read(line); return; }
    if (is(line, "edit"))   { do_edit(line); return; }
    if (is(line, "set"))    { do_set(line); return; }
    if (is(line, "path"))   { do_path(line); return; }

    char *tokens[10];
    unsigned count = 0;
    char *scan = const_cast<char *>(line);
    while (*scan && count < 10) {
        while (*scan == ' ') ++scan;
        if (!*scan) break;
        tokens[count++] = scan;
        while (*scan && *scan != ' ') ++scan;
        if (*scan) *scan++ = '\0';
    }

    char path[96];
    if (count && resolve_name(tokens[0], path, sizeof path)) {
        const unsigned argc = count - 1;
        const void *argv = argc ? static_cast<const void *>(tokens + 1) : nullptr;
        if (redos::exec(path, argc, argv) < 0) {
            cout << "[run] failed: '" << path << "'\n";
            return;
        }
        redos::wait();
        return;
    }

    cout << "unknown command: '" << (count ? tokens[0] : "") << "' - type 'help'\n";
}

}

int main(unsigned, char **) {
    if (!kbd.open("kbd")) {
        cout << "[fatal] open(\"kbd\") failed\n";
        redos::exit();
    }

    load_env();
    if (!env_get("PATH")) {
        env_set("PATH", "\\SYSTEM");
        save_env();
    }

    while(1) {
        cout << drive << "\\" << cwd << "> ";

        redos::read_line(kbd, cmd_line, sizeof cmd_line);

        execute(cmd_line);
    }
}
