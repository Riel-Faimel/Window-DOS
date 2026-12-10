#ifndef __cc_lexer_hpp
#define __cc_lexer_hpp

#include "token.hpp"

namespace cc {

class Lexer {
public:
    explicit Lexer(const char* source);
    void next(Token& out);

private:
    const char* at_;
    unsigned line_ = 1;

    void skip();
};

}

#endif
