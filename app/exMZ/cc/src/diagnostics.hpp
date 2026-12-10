#ifndef __cc_diagnostics_hpp
#define __cc_diagnostics_hpp

namespace cc {

class Diagnostics {
public:
    void error(unsigned line, const char* message, const char* near = nullptr);
    void error(const char* message, const char* near = nullptr);
    bool failed() const { return failed_; }

private:
    bool failed_ = false;
};

}

#endif
