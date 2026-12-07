#include "exCOM.hpp"
#include <SrvDevMgr/DLS.hpp>
#include <mm/mm.hpp>
//#define LocalDebug
#include <global/macro.hpp>

bool exCOM::execable(CDMHandle *win_) {
    driverletterspace->read(&buf, win_, 0, sizeof(Header));
    if (buf.magic[0] != 'E' || buf.magic[1] != 'C' || 
        buf.magic[2] != 'O' || buf.magic[3] != 'M'
    ) {
        LocalDebugInfo(kout
            << "[TM] <exception> Unknow Head: " 
            << (char)buf.magic[0] << (char)buf.magic[1] 
            << (char)buf.magic[2] << (char)buf.magic[3] 
        << '\n';)
        return false;
    } else {
        win = win_;
        return true;
    }
}

void exCOM::load() {
    const u32 text = reinterpret_cast<u32>(buf.text_start);
    const u32 data_size = static_cast<u32>(buf.data_size);
    const u32 data = data_size ? reinterpret_cast<u32>(buf.data_start) : text;
    const u32 lo = text < data ? text : data;
    const u32 text_end = text + static_cast<u32>(buf.text_size);
    const u32 data_end = data + data_size;

    // .bss 可能因为对齐不和 data_end 重合；以 header 里的 ADDR(.bss) 为准。
    const u32 bss = reinterpret_cast<u32>(buf.bss_start);
    const u32 bss_end = (bss ? bss : data_end) + static_cast<u32>(buf.bss_size);
    const u32 end = text_end > (data_end > bss_end ? data_end : bss_end)
        ? text_end
        : (data_end > bss_end ? data_end : bss_end);

    memorymanager.alloc(mem::MemSpace::current(), (lo & 0xFFFu) + (end - lo),
                        {.want = lo, .ring = 3, .write = 1});

    driverletterspace->read((void*)text, win, buf.text_offset, buf.text_size);
    if (buf.data_size > 0) {
        driverletterspace->read((void*)data, win, buf.data_offset, buf.data_size);
    }
    if (buf.bss_size > 0) {
        __builtin_memset((void*)(bss ? bss : data_end), 0, buf.bss_size);
    }

    #undef LocalDebug
    #include <global/macro.hpp>
    LocalDebugInfo(
    kout    << "[exCOM] <Info> :" 
            << "entry=" << buf.enter_point << '\n' 
            << "text off=" << buf.text_offset << '\n' 
            << "test addr=" << buf.text_start << '\n' 
            << "test size=" << buf.text_size << '\n' 
            << "data off=" << buf.data_offset << '\n' 
            << "data addr=" << buf.data_start << '\n' 
            << "data size=" << buf.data_size << "\n====\n";
    )
}