#ifndef __cc_token_hpp
#define __cc_token_hpp

namespace cc {

enum class Tok : unsigned { Eof, Id, Num, Char, Str, Punct };

struct Token {
    Tok kind = Tok::Eof;
    char text[24] = {};
    char literal[256] = {};
    unsigned num = 0;
    unsigned line = 1;
};

}

#endif
