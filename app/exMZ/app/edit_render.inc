void editor::render() {
    const rect center = ui.center();
    const rect left_area = ui.left();
    const rect right = ui.right();
    unsigned line = 0, col = 0;
    line_col(cursor, line, col);
    if (line < top) top = line;
    if (line >= top + center.h) top = line - center.h + 1;
    if (col < left) left = col;
    if (col >= left + center.w) left = col - center.w + 1;
    char title[96];
    unsigned n = 0;
    const char* tag = " edit  ";
    for (unsigned i = 0; tag[i]; ++i) title[n++] = tag[i];
    for (unsigned i = 0; path[i] && n + 1 < sizeof title; ++i) title[n++] = path[i];
    title[n] = '\0';
    ui.chrome();
    ui.title(title, dirty ? "[modified]" : "");
    ui.clear(center);
    for (unsigned r = 0; r < center.h; ++r) {
        const unsigned row_line = top + r;
        const unsigned off = line_offset(row_line);
        if (off >= len) break;
        const unsigned end = line_end(off);
        unsigned c = 0;
        for (unsigned i = off + left; i < end && c < center.w; ++i, ++c) {
            char ch = data[i];
            if (ch == '\t') ch = ' ';
            if (static_cast<unsigned char>(ch) < 0x20) ch = '.';
            ui.put(center.x + c, center.y + r, ch);
        }
        if (row_line == line && col >= left && col < left + center.w) {
            char ch = (cursor < len && data[cursor] != '\n') ? data[cursor] : ' ';
            if (static_cast<unsigned char>(ch) < 0x20) ch = ' ';
            ui.put(center.x + col - left, center.y + r, ch, redos::ui_bg, redos::ui_fg);
        }
    }
    if (left_area.has()) files.draw(ui);
    if (right.has()) {
        ui.clear(right);
        char buf[16];
        unsigned y = right.y;
        ui.puts(right.x, y++, "file", 4);
        ui.puts(right.x, y++, "----", 4);
        ++y;
        unsigned k = 0;
        while (path[k] && k + 1 < 30) ++k;
        ui.puts(right.x, y++, path, k);
        ++y;
        ui.puts(right.x, y++, "line", 4);
        number(buf, sizeof buf, line + 1);
        ui.puts(right.x, y++, buf, 10);
        ++y;
        ui.puts(right.x, y++, "col", 3);
        number(buf, sizeof buf, col + 1);
        ui.puts(right.x, y++, buf, 10);
        ++y;
        ui.puts(right.x, y++, "bytes", 5);
        number(buf, sizeof buf, len);
        ui.puts(right.x, y++, buf, 10);
        ++y;
        ui.puts(right.x, y++, dirty ? "modified" : "clean",
                dirty ? 8 : 5);
    }
    char foot[96];
    unsigned m = 0;
    const char* keys = " Ctrl-S save  Ctrl-Q quit  arrows PgUp/PgDn ";
    for (unsigned i = 0; keys[i] && m + 1 < sizeof foot; ++i) foot[m++] = keys[i];
    foot[m] = '\0';
    ui.footer(foot, message);
    ui.flush();
}
