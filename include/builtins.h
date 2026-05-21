#ifndef MINISHELL_BUILTINS_H
#define MINISHELL_BUILTINS_H

#include "command.h"

#include <string>

namespace mish {

class Shell;

// True if argv[0] names a builtin.
bool is_builtin(const std::string &name);

// True for builtins that MUST run in the shell process to have any effect
// (cd, export, exit, ...). Others (echo-like) can run in a forked child,
// which matters inside a pipeline.
bool is_parent_only_builtin(const std::string &name);

// Execute a builtin. Returns the status for $?.
int run_builtin(Shell &sh, const Command &cmd);

} // namespace mish

#endif // MINISHELL_BUILTINS_H
