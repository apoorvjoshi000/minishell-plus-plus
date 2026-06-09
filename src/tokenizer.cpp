#include "tokenizer.h"

#include <cctype>
#include <stdexcept>

namespace mish {

namespace {

bool is_op_char(char c) {
    return c == '|' || c == '<' || c == '>' || c == '&' || c == ';';
}

} // namespace

std::vector<Token> tokenize(const std::string &line) {
    std::vector<Token> out;
    const size_t n = line.size();
    size_t i = 0;

    while (i < n) {
        char c = line[i];

        // Skip unquoted whitespace between tokens.
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }

        // Comment: everything after an unquoted '#' is ignored.
        if (c == '#') break;

        // Operators. Check the two-char forms first.
        if (c == '|') {
            if (i + 1 < n && line[i + 1] == '|') {
                out.push_back({TokKind::OrIf, "||", false, true}); i += 2;
            } else {
                out.push_back({TokKind::Pipe, "|", false, true}); ++i;
            }
            continue;
        }
        if (c == '&') {
            if (i + 1 < n && line[i + 1] == '&') {
                out.push_back({TokKind::AndIf, "&&", false, true}); i += 2;
            } else {
                out.push_back({TokKind::Amp, "&", false, true}); ++i;
            }
            continue;
        }
        if (c == ';') { out.push_back({TokKind::Semi, ";", false, true}); ++i; continue; }
        if (c == '<') { out.push_back({TokKind::RedirIn, "<", false}); ++i; continue; }
        if (c == '>') {
            if (i + 1 < n && line[i + 1] == '>') {
                out.push_back({TokKind::RedirApp, ">>", false});
                i += 2;
            } else {
                out.push_back({TokKind::RedirOut, ">", false});
                ++i;
            }
            continue;
        }
        // "2>" stderr redirection. Only when the 2 is its own token start.
        if (c == '2' && i + 1 < n && line[i + 1] == '>') {
            out.push_back({TokKind::RedirErr, "2>", false});
            i += 2;
            continue;
        }

        // Otherwise a word, possibly spanning quotes and escapes.
        std::string word;
        bool any_quote = false;
        bool had_single = false;
        while (i < n) {
            char d = line[i];
            if (std::isspace(static_cast<unsigned char>(d)) || is_op_char(d)) break;
            // A bare '2>' starting mid-word still ends the word at the 2.
            if (d == '2' && i + 1 < n && line[i + 1] == '>') break;

            if (d == '\\') {
                if (i + 1 < n) { word.push_back(line[i + 1]); i += 2; }
                else { ++i; } // trailing backslash dropped
                continue;
            }
            if (d == '\'') {
                any_quote = true;
                had_single = true;
                ++i;
                while (i < n && line[i] != '\'') word.push_back(line[i++]);
                if (i >= n) throw std::runtime_error("unterminated single quote");
                ++i; // closing '
                continue;
            }
            if (d == '"') {
                any_quote = true;
                ++i;
                while (i < n && line[i] != '"') {
                    if (line[i] == '\\' && i + 1 < n &&
                        (line[i + 1] == '"' || line[i + 1] == '\\')) {
                        word.push_back(line[i + 1]);
                        i += 2;
                    } else {
                        word.push_back(line[i++]);
                    }
                }
                if (i >= n) throw std::runtime_error("unterminated double quote");
                ++i; // closing "
                continue;
            }
            word.push_back(d);
            ++i;
        }
        out.push_back({TokKind::Word, word, !any_quote, !had_single});
    }

    return out;
}

} // namespace mish
