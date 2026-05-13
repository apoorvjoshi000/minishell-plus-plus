#ifndef MINISHELL_GLOB_H
#define MINISHELL_GLOB_H

#include <string>
#include <vector>

namespace mish {

// Match a single path component against a glob pattern supporting
// '*' (any run), '?' (one char), and '[abc]' / '[a-z]' / '[!abc]' classes.
// This is our own matcher (no libc fnmatch) so the behavior is defensible.
bool glob_match(const std::string &pattern, const std::string &name);

// Expand a shell word against the filesystem. If the word contains no
// glob metacharacters, returns {word} unchanged. If it does and matches
// nothing, returns {word} unchanged too (bash's default nullglob-off
// behavior). Otherwise returns the sorted matching paths.
std::vector<std::string> glob_expand(const std::string &word);

// True if the word contains an unescaped glob metacharacter.
bool has_glob_meta(const std::string &word);

} // namespace mish

#endif // MINISHELL_GLOB_H
