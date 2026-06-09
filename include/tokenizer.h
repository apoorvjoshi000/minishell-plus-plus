#ifndef MINISHELL_TOKENIZER_H
#define MINISHELL_TOKENIZER_H

#include <string>
#include <vector>

namespace mish {

enum class TokKind {
    Word,      // a bare word or quoted string
    Pipe,      // |
    RedirOut,  // >
    RedirApp,  // >>
    RedirIn,   // <
    RedirErr,  // 2>
    Amp,       // &
    Semi,      // ;
    AndIf,     // &&
    OrIf,      // ||
};

struct Token {
    TokKind kind;
    std::string text; // for Word: the unquoted contents
    // True when the word contained no quoting, so it is eligible for glob
    // expansion later. Quoted words ("*.cpp") are taken literally.
    bool glob_eligible = true;
    // True unless the word contained single-quoted text. Single quotes are
    // literal, so they suppress variable/tilde expansion; double quotes do not.
    bool expandable = true;
};

// Split a command line into tokens. Handles single quotes (literal),
// double quotes (literal except they still group), backslash escapes,
// and the operators | < > >> 2> &. Throws std::runtime_error on an
// unterminated quote so the caller can report a parse error.
std::vector<Token> tokenize(const std::string &line);

} // namespace mish

#endif // MINISHELL_TOKENIZER_H
