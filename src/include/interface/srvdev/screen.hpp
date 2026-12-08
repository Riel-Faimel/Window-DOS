#ifndef __include_interface_srvdev_screen_hpp
#define __include_interface_srvdev_screen_hpp

#include <global/type.hpp>

class Screen {
public:
    class Pixel {
        u32 data = 0;
    public:
        Pixel() = default;
        Pixel(const Pixel &oth): data{oth.data} {}
        Pixel &operator = (const Pixel &oth) { data = oth.data; return *this; }

        explicit Pixel(u32 data_): data{data_} {}
        explicit operator u32 () const { return data; }
    };

    class Row {
    public:
        virtual Pixel &operator[](unsigned x) = 0;
    };

    virtual Row &operator[](unsigned y) = 0;
    virtual unsigned width() const = 0;
    virtual unsigned height() const = 0;
    virtual void flush() = 0;

    /** 等一帧/垂直回扫；不支持同步的 Screen 可以什么都不做。 */
    virtual void wait() {}
};

#endif