#ifndef MINISHELL_EXPAND_H
#define MINISHELL_EXPAND_H

#include <string>

namespace mish {

// Expand a single word: a leading ~ becomes $HOME, and $VAR / ${VAR} / $? /
// $$ are substituted. $? is the last command's exit status; $$ is the shell
// pid. An undefined variable expands to the empty string, like bash. Single
// quotes suppress this (the tokenizer marks those words non-expandable);
// double quotes still allow it.
std::string expand_word(const std::string &word, int last_status);

} // namespace mish

#endif // MINISHELL_EXPAND_H
