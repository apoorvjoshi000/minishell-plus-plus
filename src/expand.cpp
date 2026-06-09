#include "expand.h"

#include <unistd.h>

#include <cctype>
#include <cstdlib>

namespace mish {

namespace {
bool name_start(char c) { return std::isalpha((unsigned char)c) || c == '_'; }
bool name_char(char c) { return std::isalnum((unsigned char)c) || c == '_'; }
} // namespace

std::string expand_word(const std::string &w, int last_status) {
    std::string out;
    size_t i = 0;

    // Leading ~ or ~/ expands to $HOME.
    if (!w.empty() && w[0] == '~' && (w.size() == 1 || w[1] == '/')) {
        const char *home = getenv("HOME");
        out += home ? home : "~";
        i = 1;
    }

    for (; i < w.size(); ++i) {
        if (w[i] != '$' || i + 1 >= w.size()) { out += w[i]; continue; }

        char n = w[i + 1];
        if (n == '?') { out += std::to_string(last_status); ++i; continue; }
        if (n == '$') { out += std::to_string((int)getpid()); ++i; continue; }

        if (n == '{') {
            size_t close = w.find('}', i + 2);
            if (close != std::string::npos) {
                std::string name = w.substr(i + 2, close - (i + 2));
                const char *v = getenv(name.c_str());
                if (v) out += v;
                i = close;
                continue;
            }
            out += '$'; // unterminated ${ : leave the $ literal
            continue;
        }

        if (name_start(n)) {
            size_t j = i + 1;
            while (j < w.size() && name_char(w[j])) ++j;
            std::string name = w.substr(i + 1, j - (i + 1));
            const char *v = getenv(name.c_str());
            if (v) out += v;
            i = j - 1;
            continue;
        }

        out += '$'; // $ before a non-name char is literal
    }

    return out;
}

} // namespace mish
