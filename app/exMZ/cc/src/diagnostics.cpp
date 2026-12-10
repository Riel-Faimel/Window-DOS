#include "diagnostics.hpp"
#include "out.hpp"

namespace cc {

void Diagnostics::error(unsigned line, const char* message, const char* near) {
    if (failed_) return;

    redos::cout << "[cc] line " << line << ": " << message;
    if (near && near[0]) redos::cout << " near '" << near << "'";
    redos::cout << '\n';

    failed_ = true;
}

void Diagnostics::error(const char* message, const char* near) {
    if (failed_) return;

    redos::cout << "[cc] " << message;
    if (near && near[0]) redos::cout << " '" << near << "'";
    redos::cout << '\n';

    failed_ = true;
}

}
