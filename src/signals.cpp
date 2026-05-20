#include "signals.h"

#include <unistd.h>

namespace mish {

volatile sig_atomic_t g_sigchld_pending = 0;

namespace {

void sigchld_handler(int) {
    // Only flag work for later. waitpid() itself is async-signal-safe, but
    // mutating the C++ job table is not, so we defer that to the main loop.
    g_sigchld_pending = 1;
}

} // namespace

void install_shell_signals() {
    struct sigaction ign{};
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    ign.sa_flags = 0;

    sigaction(SIGINT, &ign, nullptr);
    sigaction(SIGQUIT, &ign, nullptr);
    sigaction(SIGTSTP, &ign, nullptr);
    sigaction(SIGTTIN, &ign, nullptr); // ignore so reads as bg don't stop us
    sigaction(SIGTTOU, &ign, nullptr); // ignore so tcsetpgrp doesn't stop us

    struct sigaction chld{};
    chld.sa_handler = sigchld_handler;
    sigemptyset(&chld.sa_mask);
    // SA_RESTART so a blocked read() at the prompt resumes; we still notice
    // the pending flag on the next loop iteration. We deliberately do NOT set
    // SA_NOCLDSTOP, because we want SIGCHLD when a child stops (Ctrl-Z) too.
    chld.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &chld, nullptr);
}

void reset_child_signals() {
    struct sigaction dfl{};
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    dfl.sa_flags = 0;
    sigaction(SIGINT, &dfl, nullptr);
    sigaction(SIGQUIT, &dfl, nullptr);
    sigaction(SIGTSTP, &dfl, nullptr);
    sigaction(SIGTTIN, &dfl, nullptr);
    sigaction(SIGTTOU, &dfl, nullptr);
    sigaction(SIGCHLD, &dfl, nullptr);
}

} // namespace mish
