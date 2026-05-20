#ifndef MINISHELL_SIGNALS_H
#define MINISHELL_SIGNALS_H

#include <csignal>

namespace mish {

// Set by the SIGCHLD handler so the main loop knows to reap. Reading and
// clearing a volatile sig_atomic_t is the async-signal-safe handshake; the
// actual waitpid() + job-table update happens in normal code, never in the
// handler (a std::list is not async-signal-safe to touch).
extern volatile sig_atomic_t g_sigchld_pending;

// Interactive shell signal setup: ignore the job-control signals
// (SIGINT/SIGQUIT/SIGTSTP/SIGTTIN/SIGTTOU) so Ctrl-C and Ctrl-Z at the
// prompt steer the foreground job, not the shell itself, and install the
// SIGCHLD handler.
void install_shell_signals();

// Restore default dispositions in a freshly forked child before exec, so
// the child responds normally to Ctrl-C / Ctrl-Z.
void reset_child_signals();

} // namespace mish

#endif // MINISHELL_SIGNALS_H
