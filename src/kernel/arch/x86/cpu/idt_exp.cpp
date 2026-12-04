#pragma GCC optimize("Os")
#pragma GCC diagnostic ignored "-Wwrite-strings"
#include "_idt.hpp"

namespace {

void struct_output(const char *str1, errcode_frame *frame, char *str2) {
    kout << "[IDT] hard exception\n"
         << str1
         << "\n    code address: " << frame->eip
         << "\n    cs: " << frame->cs
         << "\n    eflag: " << frame->eflags;
    if ((frame->errcode & 0b0100) != 0)
    kout << "\n    stack seg: " << frame->ss
         << "\n    stack address: " << frame->esp;
    kout << "\n    error code: " << frame->errcode
         << "\nmore information:\n" << str2;
}
void struct_output(const char *str1, no_errcode_frame *frame, char *str2) {
    kout << "[IDT] hard exception\n"
         << str1
         << "\n    code address: " << frame->eip
         << "\n    cs: " << frame->cs
         << "\n    eflag: " << frame->eflags
         << "\nmore information:\n" << str2;
}
void struct_output(const char *str1, char *str2) {
    kout << "[IDT] hard exception\n"
         << str1
         << "\nmore information:\n" << str2;
}

unsigned long long _time_count = 0;

} // namespace 

namespace arch {

IDT::IDT(volatile IDT_item *tab):idt_base(tab){
    static_assert(sizeof(IDT_item) == 8, "error");
    struct {
        unsigned short _1;
        unsigned _2;
    }__attribute__((packed)) idtr;
    idtr._1 = 256 * sizeof(IDT_item) - 1;
    idtr._2 = (unsigned )idt_base;
    asm volatile (
        "lidt %0"
        : 
        : "m"(idtr)
        : "memory"
    );

    regist(&DE_handler, static_cast<unsigned>(IDNT::_DE)); //除零异常
    regist(&OF_handler, static_cast<unsigned>(IDNT::_OF)); //溢出
    regist(&UD_handler, static_cast<unsigned>(IDNT::_UD)); //无效指令
    regist(&NM_handler, static_cast<unsigned>(IDNT::_NM)); //设备不可用
    regist(&DF_handler, static_cast<unsigned>(IDNT::_DF), 0x08, 0); //双重错误
    regist(&GP_handler, static_cast<unsigned>(IDNT::_GP)); //通用保护错误
    regist(&PF_handler, static_cast<unsigned>(IDNT::_PF)); //缺页
    regist(&basic_time_handler, 48); //基本时钟中断

#ifdef _DEBUG
    kout << "[CPU] IDT: " << (void *)tab << '\n';
#endif
};

void IDT::regist(
    void (*handler)(void), unsigned internum, unsigned short sec, 
    unsigned char DPL, bool _32_or_16
) volatile {
    new ((void *)&idt_base[internum]) descrptor::IDTEntry::IG {
        .addr_low = (unsigned short)(reinterpret_cast<unsigned>(handler) & 0xFFFF),
        .selector = sec, .is_32_bits_or_16_bits = (unsigned char)(_32_or_16?1:0),
        .zero = 0, .DPL = DPL, 
        .addr_high = (unsigned short)((reinterpret_cast<unsigned>(handler) >> 16) & 0xFFFF),
    };
}

bool IDT::had_handler(unsigned i) const{
    if(idt_base[i].Int_Gate.exist)return true;
    else return false;
}

extern "C" {

void DE_handler_c(no_errcode_frame* frame){
    struct_output("#DE", frame, "");
    throw "#DE";
}
void OF_handler_c(){
    struct_output("#OF", "");
    throw "#DE";
}
__attribute__((optimize("O0")))
void UD_handler_c(no_errcode_frame *frame){
    struct_output("#UD", frame, "");
    throw "#UD";
}
void NM_handler_c(){
    struct_output("#NM", "");
    throw "#NM";
}
void DF_handler_c(){
    struct_output("#DF", "");
    throw "#DF";
}
void GP_handler_c(errcode_frame *frame){
    char *output = nullptr;
    auto err = frame->errcode;
    bool is_extern = err & 1;
    bool is_IDT = err & 2;
    bool is_LDT = err & 4;
    u16 seg = err & 0xFFF8;
    if (is_extern) {
        output = "extern device exception\n";
    } else {
        if (is_IDT) {
            output = "IDT\n";
        } else {
            if (is_LDT)
            output = "LDT\n";
            else
            output = "GDT\n";
        }
    }
    struct_output("#GP", frame, output);
    u16 fs;
    asm volatile("mov %%fs, %0\n" :"=r"(fs)::);
    throw ((u32)fs << 16) | seg;
}
__attribute__((optimize("O0")))
void basic_time_handler_c(){ _time_count++; };

// 缺页：把出错地址和指令地址打出来，然后照常交给 GEH。
// 出错地址在 cr2，eip 在错误码帧里（#PF 和 #GP 一样会压 error code）。
void PF_handler_c(errcode_frame *frame){
    unsigned cr2;
    asm volatile ("mov %%cr2, %0" : "=r"(cr2));

    kout << "[IDT] page fault\n"
         << "    addr: " << (void *)cr2
         << "\n    eip: " << (void *)frame->eip
         << "\n    cs: " << (void *)frame->cs
         << "\n    error code: " << frame->errcode;
    if ((frame->errcode & 0b0100) != 0)
        kout << "\n    stack: " << (void *)frame->esp;
    kout << '\n';
    throw "#PF";
}

}
    
} // namespace arch 