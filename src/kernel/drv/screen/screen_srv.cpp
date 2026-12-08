#include "screen_srv.hpp"
#include <global/init.hpp>

void screen_output::putc(char ch) {
    if (graphics) { graphics->write(&ch, 1); return; }
    VGA_screen._prt(ch);
}

void screen_output::write(const char *buf, size_t len) {
    if (graphics) { graphics->write(buf, len); return; }
    for (size_t i = 0; i < len; ++i) VGA_screen._prt(buf[i]);
}

extern "C" {
    void kprint(char *string){
        if (!string) return;
        size_t n = 0;
        while (string[n]) ++n;
        vgatextout.write(string, n);
    }

    void print_hex(unsigned short val, bool a){
        const char *hex_digits = "0123456789ABCDEF";
        char hex_str[7];
        hex_str[0] = '0';
        hex_str[1] = 'x';
        hex_str[2] = hex_digits[(val >> 12) & 0x0F];
        hex_str[3] = hex_digits[(val >> 8) & 0x0F];
        hex_str[4] = hex_digits[(val >> 4) & 0x0F];
        hex_str[5] = hex_digits[val & 0x0F];
        hex_str[6] = '\0';
        if(a)kprint(hex_str);
        else kprint(hex_str+2);
    }
}

void kprint(const char * str) { kprint(const_cast<char *>(str)); }

void kprint(char *string, char end){
    if (!string) return;
    size_t n = 0;
    while (string[n] && string[n] != end) ++n;
    vgatextout.write(string, n);
}

void print_hex(unsigned char val, bool a) {
    const char *hex_digits = "0123456789ABCDEF";
    char hex_str[5];
    hex_str[0] = '0';
    hex_str[1] = 'x';
    hex_str[2] = hex_digits[(val >> 4) & 0x0F];
    hex_str[3] = hex_digits[val & 0x0F];
    hex_str[4] = '\0';
    if(a)kprint(hex_str);
    else kprint(hex_str+2);
}

void print_hex(unsigned val, bool a){
    const char *hex_digits = "0123456789ABCDEF";
    char hex_str[11];
    hex_str[0] = '0';
    hex_str[1] = 'x';
    hex_str[2] = hex_digits[(val >> 28) & 0x0F];
    hex_str[3] = hex_digits[(val >> 24) & 0x0F];
    hex_str[4] = hex_digits[(val >> 20) & 0x0F];
    hex_str[5] = hex_digits[(val >> 16) & 0x0F];
    hex_str[6] = hex_digits[(val >> 12) & 0x0F];
    hex_str[7] = hex_digits[(val >> 8) & 0x0F];
    hex_str[8] = hex_digits[(val >> 4) & 0x0F];
    hex_str[9] = hex_digits[val & 0x0F];
    hex_str[10]= '\0';
    if(a)kprint(hex_str);
    else kprint(hex_str+2);
}

void print_char(char ch){
    vgatextout.putc(ch);
}

InitPriority(init_order::screen) screen_output vgatextout;
