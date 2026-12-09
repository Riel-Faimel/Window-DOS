#ifndef __include_interface_exec_form_hpp
#define __include_interface_exec_form_hpp

#include <interface/wm/wh.hpp>

class FormParserLoader {
public:
    virtual bool parseloadable(CDMHandle *) = 0;
    virtual void load() = 0;
    virtual void *get_entry_point() const = 0;
    virtual ~FormParserLoader() = default;
};


#endif