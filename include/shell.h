#ifndef MINISHELL_SHELL_H
#define MINISHELL_SHELL_H

#include "allocator.h"
#include "command.h"
#include "history.h"
#include "jobs.h"

#include <deque>
#include <string>
#include <termios.h>

namespace mish {

// Owns all shell-wide state: job table, history, the internal allocator,
// terminal ownership, and the interactive flag. A single instance lives in
// main() and is threaded through the executor and builtins.
class Shell {
public:
    Shell();

    int repl(); // interactive read-eval-print loop; returns exit status

    // Run one already-parsed pipeline. Returns the status used for $?.
    int run_pipeline(Pipeline &pl);

    // Read a line: raw-mode editor when interactive, plain getline otherwise.
    bool read_line(std::string &out);

    // Reap any background children that changed state, printing notifications.
    void reap_and_notify(bool print_done);

    // Job-control helpers used by the fg/bg builtins.
    void put_job_foreground(Job &job, bool cont);
    void put_job_background(Job &job, bool cont);
    void wait_for_job(Job &job);

    History &history() { return history_; }
    JobTable &jobs() { return jobs_; }
    FreeListAllocator &arena() { return arena_; }
    int last_status() const { return last_status_; }
    void set_last_status(int s) { last_status_ = s; }
    bool interactive() const { return interactive_; }
    pid_t shell_pgid() const { return shell_pgid_; }
    int terminal_fd() const { return terminal_fd_; }
    bool &should_exit() { return should_exit_; }

private:
    History history_;
    JobTable jobs_;
    FreeListAllocator arena_{1u << 20};
    int last_status_ = 0;
    bool interactive_ = false;
    bool should_exit_ = false;
    pid_t shell_pgid_ = 0;
    int terminal_fd_ = -1;
    struct termios shell_tmodes_{};
    std::string hist_path_;

    // A ring of the most recent command lines, stored in the from-scratch
    // arena rather than the system heap. This is what `meminfo` reports on:
    // it keeps the allocator continuously exercised (allocate on each command,
    // free the evicted one) so fragmentation and coalescing are observable.
    std::deque<char *> journal_;
    void journal(const std::string &line);

    void init_interactive();
    std::string prompt() const;
};

} // namespace mish

#endif // MINISHELL_SHELL_H
