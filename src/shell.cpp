#include "shell.h"

#include "lineedit.h"
#include "parser.h"
#include "signals.h"

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace mish {

Shell::Shell() {
    interactive_ = isatty(STDIN_FILENO);
    terminal_fd_ = STDIN_FILENO;
    const char *home = getenv("HOME");
    hist_path_ = std::string(home ? home : ".") + "/.minishell_history";
    history_.load(hist_path_);
}

void Shell::init_interactive() {
    if (!interactive_) return;

    // Wait until the shell is in the foreground (the terminal's controlling
    // group), then take over: become a process-group leader and grab the
    // terminal. This is the standard job-control bootstrap.
    while (tcgetpgrp(terminal_fd_) != (shell_pgid_ = getpid()))
        kill(-shell_pgid_, SIGTTIN);

    install_shell_signals();

    shell_pgid_ = getpid();
    if (setpgid(shell_pgid_, shell_pgid_) < 0 && errno != EPERM) {
        std::perror("minishell: setpgid");
    }
    tcsetpgrp(terminal_fd_, shell_pgid_);
    tcgetattr(terminal_fd_, &shell_tmodes_);
}

std::string Shell::prompt() const {
    return "mish> ";
}

void Shell::journal(const std::string &line) {
    constexpr size_t kKeep = 16;
    void *p = arena_.allocate(line.size() + 1);
    if (p) {
        std::memcpy(p, line.c_str(), line.size() + 1);
        journal_.push_back(static_cast<char *>(p));
    }
    while (journal_.size() > kKeep) {
        arena_.deallocate(journal_.front());
        journal_.pop_front();
    }
}

bool Shell::read_line(std::string &out) {
    if (interactive_) {
        LineEditor ed(terminal_fd_, history_);
        return ed.read_line(prompt(), out);
    }
    // Non-interactive (piped script): plain line input, no prompt.
    if (!std::getline(std::cin, out)) return false;
    return true;
}

int Shell::repl() {
    init_interactive();

    while (!should_exit_) {
        // Reap finished background jobs and announce them before prompting.
        reap_and_notify(true);

        std::string line;
        if (!read_line(line)) { if (interactive_) std::printf("\n"); break; }

        // Ignore blank lines.
        bool blank = line.find_first_not_of(" \t") == std::string::npos;
        if (blank) continue;

        history_.add(line);
        journal(line);

        try {
            // Expand each segment just before running it, so a variable set
            // earlier in the same line (X=1; echo $X) is already in scope.
            for (auto &seg : split_segments(line)) {
                if (seg.run_if == RunIf::OnSuccess && last_status_ != 0) continue;
                if (seg.run_if == RunIf::OnFailure && last_status_ == 0) continue;
                Pipeline pl = parse(seg.tokens, line, last_status_);
                if (!pl.empty()) run_pipeline(pl);
            }
        } catch (const std::exception &e) {
            std::fprintf(stderr, "minishell: %s\n", e.what());
            set_last_status(2);
        }
    }

    history_.save(hist_path_);
    return last_status_;
}

} // namespace mish
