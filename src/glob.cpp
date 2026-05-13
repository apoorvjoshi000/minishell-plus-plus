#include "glob.h"

#include <algorithm>
#include <dirent.h>

namespace mish {

bool has_glob_meta(const std::string &w) {
    for (char c : w)
        if (c == '*' || c == '?' || c == '[') return true;
    return false;
}

// Recursive backtracking matcher. Patterns are tiny so this is plenty.
bool glob_match(const std::string &pat, const std::string &name) {
    size_t p = 0, s = 0;
    // Remember the last '*' position so we can backtrack greedily.
    size_t star = std::string::npos, star_s = 0;

    while (s < name.size()) {
        if (p < pat.size() && pat[p] == '*') {
            star = p++;
            star_s = s;
            continue;
        }
        if (p < pat.size() && pat[p] == '?') {
            ++p; ++s;
            continue;
        }
        if (p < pat.size() && pat[p] == '[') {
            // Parse a character class [..], optional leading '!' negates.
            size_t q = p + 1;
            bool neg = false;
            if (q < pat.size() && pat[q] == '!') { neg = true; ++q; }
            bool matched = false;
            while (q < pat.size() && pat[q] != ']') {
                if (q + 2 < pat.size() && pat[q + 1] == '-' && pat[q + 2] != ']') {
                    if (name[s] >= pat[q] && name[s] <= pat[q + 2]) matched = true;
                    q += 3;
                } else {
                    if (name[s] == pat[q]) matched = true;
                    ++q;
                }
            }
            if (q < pat.size()) ++q; // skip ']'
            if (matched != neg) { p = q; ++s; continue; }
            // No class match: fall through to backtracking below.
        } else if (p < pat.size() && pat[p] == name[s]) {
            ++p; ++s;
            continue;
        }

        // Mismatch: backtrack to the last '*' if there was one.
        if (star != std::string::npos) {
            p = star + 1;
            s = ++star_s;
            continue;
        }
        return false;
    }
    // Consume any trailing '*' in the pattern.
    while (p < pat.size() && pat[p] == '*') ++p;
    return p == pat.size();
}

std::vector<std::string> glob_expand(const std::string &word) {
    if (!has_glob_meta(word)) return {word};

    // Split into directory part and pattern part on the last '/'.
    std::string dir = ".";
    std::string pat = word;
    bool had_slash = false;
    auto slash = word.find_last_of('/');
    if (slash != std::string::npos) {
        dir = (slash == 0) ? "/" : word.substr(0, slash);
        pat = word.substr(slash + 1);
        had_slash = true;
    }

    DIR *d = opendir(dir.c_str());
    if (!d) return {word};

    std::vector<std::string> matches;
    struct dirent *ent;
    while ((ent = readdir(d)) != nullptr) {
        std::string name = ent->d_name;
        // A leading '.' is only matched by an explicit leading '.' in pattern.
        if (!name.empty() && name[0] == '.' && (pat.empty() || pat[0] != '.'))
            continue;
        if (glob_match(pat, name)) {
            if (had_slash)
                matches.push_back(dir == "/" ? "/" + name : dir + "/" + name);
            else
                matches.push_back(name);
        }
    }
    closedir(d);

    if (matches.empty()) return {word}; // nullglob off: keep literal
    std::sort(matches.begin(), matches.end());
    return matches;
}

} // namespace mish
