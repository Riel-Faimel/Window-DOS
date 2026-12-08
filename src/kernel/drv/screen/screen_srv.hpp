#ifndef __kernel_drv_screen_screen_srv_hpp
#define __kernel_drv_screen_screen_srv_hpp

#include <global/type.hpp>
#include <stdio>
#include "vga.hpp"
extern "C" { void kprint(char *); 
void print_hex(unsigned short val, bool is_add_a_prefix = true);}
void kprint(const char *str);
void kprint(char *str, char);
void print_hex(unsigned char val, bool is_add_a_prefix = true);
void print_hex(unsigned val, bool is_add_a_prefix = true);
void print_char(char);

/**
 * 屏幕输出。kout 的后端始终是它：
 * 没装图形控制台时写 VGA 文本，装了之后转发给 GraphicsConsole。
 */
class screen_output : public OBackend {
    VGA_text_mode VGA_screen;
    OBackend *graphics = nullptr;
    friend void print_char(char);
    friend void kprint(char *);
    friend void kprint(char *, char);
public:
    void set_graphics(OBackend *backend) { graphics = backend; }
    bool graphics_active() const { return graphics != nullptr; }

    void putc(char ch);
    void write(const char *buf, size_t len) override;
};
extern screen_output vgatextout;

#endif
