#include "shell.h"

#include "builtins.h"
#include "security.h"
#include "signals.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>

namespace mish {

namespace {

ForkGuard g_fork_guard;

double monotonic_seconds() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// Open the file for one redirection and dup it onto the right fd. Runs in the
// child after fork, so a failure just prints and aborts that child.
bool apply_redir(const Redirection &r) {
    int fd = -1, target = -1;
    switch (r.kind) {
        case RedirKind::InFile:
            fd = open(r.target.c_str(), O_RDONLY);
            target = STDIN_FILENO;
            break;
        case RedirKind::OutFile:
            fd = open(r.target.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            target = STDOUT_FILENO;
            break;
        case RedirKind::OutAppend:
            fd = open(r.target.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
            target = STDOUT_FILENO;
            break;
        case RedirKind::ErrFile:
            fd = open(r.target.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            target = STDERR_FILENO;
            break;
    }
    if (fd < 0) {
        std::fprintf(stderr, "minishell: %s: %s\n", r.target.c_str(),
                     std::strerror(errno));
        return false;
    }
    if (dup2(fd, target) < 0) { close(fd); return false; }
    if (fd != target) close(fd);
    return true;
}

// A NAME=VALUE token: a valid identifier followed by '='.
bool is_assignment(const std::string &s) {
    size_t eq = s.find('=');
    if (eq == 0 || eq == std::string::npos) return false;
    if (!(std::isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
    for (size_t i = 1; i < eq; ++i)
        if (!(std::isalnum((unsigned char)s[i]) || s[i] == '_')) return false;
    return true;
}

char **to_argv(const std::vector<std::string> &args) {
    char **argv = new char *[args.size() + 1];
    for (size_t i = 0; i < args.size(); ++i)
        argv[i] = const_cast<char *>(args[i].c_str());
    argv[args.size()] = nullptr;
    return argv;
}

} // namespace

int Shell::run_pipeline(Pipeline &pl) {
    if (pl.empty()) return last_status_;

    // Bare assignments with no command (X=1 Y=2) set shell variables. The
    // values are already expanded by the parser. A command prefixed with
    // assignments (X=1 cmd) runs normally; use "X=1; cmd" to set then run.
    if (pl.stages.size() == 1 && !pl.background && pl.stages[0].redirs.empty()) {
        const auto &argv = pl.stages[0].argv;
        bool all_assign = !argv.empty();
        for (const auto &a : argv)
            if (!is_assignment(a)) { all_assign = false; break; }
        if (all_assign) {
            for (const auto &a : argv) {
                size_t eq = a.find('=');
                setenv(a.substr(0, eq).c_str(), a.substr(eq + 1).c_str(), 1);
            }
            last_status_ = 0;
            return 0;
        }
    }

    // A lone builtin runs in the shell process: state-mutating ones (cd,
    // export, exit, fg, bg) need it to take effect, and display ones (jobs,
    // history, meminfo) need to see live state rather than a forked copy.
    // Inside a pipeline or with redirection it runs in a child instead, so
    // `history | tail` still works.
    if (pl.stages.size() == 1 && !pl.background) {
        const Command &c = pl.stages[0];
        if (!c.argv.empty() && is_builtin(c.argv[0]) && c.redirs.empty()) {
            last_status_ = run_builtin(*this, c);
            return last_status_;
        }
    }

    // Fork-bomb guard: refuse launches when the spawn rate is abnormal.
    if (!g_fork_guard.allow(monotonic_seconds())) {
        std::fprintf(stderr,
                     "minishell: fork-rate limit hit (%zu launches/2s) - refusing\n",
                     g_fork_guard.recent_count(monotonic_seconds()));
        last_status_ = 1;
        return last_status_;
    }

    const size_t n = pl.stages.size();

    // Create the N-1 pipes connecting the stages.
    std::vector<std::array<int, 2>> pipes(n > 0 ? n - 1 : 0);
    for (size_t i = 0; i + 1 < n; ++i) {
        if (pipe(pipes[i].data()) < 0) {
            std::perror("minishell: pipe");
            last_status_ = 1;
            return last_status_;
        }
    }

    pid_t pgid = 0;
    std::vector<pid_t> pids(n, 0);

    for (size_t i = 0; i < n; ++i) {
        const Command &cmd = pl.stages[i];
        int in_fd = (i == 0) ? STDIN_FILENO : pipes[i - 1][0];
        int out_fd = (i + 1 == n) ? STDOUT_FILENO : pipes[i][1];

        pid_t pid = fork();
        if (pid < 0) { std::perror("minishell: fork"); break; }

        if (pid == 0) {
            // ---- child ----
            pid_t self = getpid();
            pid_t target_pgid = (pgid == 0) ? self : pgid;
            setpgid(self, target_pgid);
            if (!pl.background)
                tcsetpgrp(terminal_fd_, target_pgid);
            reset_child_signals();

            if (in_fd != STDIN_FILENO) dup2(in_fd, STDIN_FILENO);
            if (out_fd != STDOUT_FILENO) dup2(out_fd, STDOUT_FILENO);

            // Close every pipe fd in the child; the dup2'd copies survive.
            for (auto &pr : pipes) { close(pr[0]); close(pr[1]); }

            for (const auto &r : cmd.redirs)
                if (!apply_redir(r)) _exit(1);

            if (!cmd.argv.empty() && is_builtin(cmd.argv[0]))
                _exit(run_builtin(*this, cmd));

            char **argv = to_argv(cmd.argv);
            execvp(argv[0], argv);
            std::fprintf(stderr, "minishell: %s: %s\n", argv[0],
                         std::strerror(errno));
            _exit(127);
        }

        // ---- parent ----
        if (pgid == 0) pgid = pid;
        // Set the group from the parent side too, defeating the fork/exec race.
        setpgid(pid, pgid);
        pids[i] = pid;
    }

    // Parent closes all pipe fds so readers see EOF when writers exit.
    for (auto &pr : pipes) { close(pr[0]); close(pr[1]); }

    Job &job = jobs_.add(pgid, pl.text, pl.background);
    for (size_t i = 0; i < n; ++i)
        if (pids[i] > 0) job.procs.push_back(Process{pids[i], false, false, 0});

    if (pl.background) {
        if (interactive_)
            std::printf("[%d] %d\n", job.id, (int)pgid);
        last_status_ = 0;
    } else {
        wait_for_job(job);
        last_status_ = job.procs.empty() ? 0 : last_status_;
    }
    jobs_.reap_done();
    return last_status_;
}

void Shell::wait_for_job(Job &job) {
    if (interactive_) tcsetpgrp(terminal_fd_, job.pgid);

    int status = 0;
    pid_t pid;
    while ((pid = waitpid(-job.pgid, &status, WUNTRACED)) > 0) {
        jobs_.record_status(pid, status);
        // Track the status of the last stage for $? semantics.
        if (!job.procs.empty() && pid == job.procs.back().pid) {
            if (WIFEXITED(status)) last_status_ = WEXITSTATUS(status);
            else if (WIFSIGNALED(status)) last_status_ = 128 + WTERMSIG(status);
        }
        if (job.is_stopped() || job.is_done()) break;
    }

    if (interactive_) {
        // Reclaim the terminal for the shell.
        tcsetpgrp(terminal_fd_, shell_pgid_);
        tcsetattr(terminal_fd_, TCSADRAIN, &shell_tmodes_);
    }

    if (job.is_stopped() && interactive_)
        std::printf("\n[%d]+ Stopped\t%s\n", job.id, job.command.c_str());
}

void Shell::put_job_foreground(Job &job, bool cont) {
    job.background = false;
    if (interactive_) tcsetpgrp(terminal_fd_, job.pgid);
    if (cont) {
        // Clear stopped flags and resume the whole group.
        for (auto &p : job.procs) p.stopped = false;
        if (kill(-job.pgid, SIGCONT) < 0) std::perror("minishell: SIGCONT");
    }
    wait_for_job(job);
}

void Shell::put_job_background(Job &job, bool cont) {
    job.background = true;
    if (cont) {
        for (auto &p : job.procs) p.stopped = false;
        if (kill(-job.pgid, SIGCONT) < 0) std::perror("minishell: SIGCONT");
    }
}

void Shell::reap_and_notify(bool print_done) {
    g_sigchld_pending = 0;
    int status = 0;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0)
        jobs_.record_status(pid, status);

    if (print_done) {
        for (auto &j : jobs_.jobs()) {
            if (j.is_done() && !j.notified && j.background) {
                std::printf("[%d]+ Done\t%s\n", j.id, j.command.c_str());
                j.notified = true;
            }
        }
    }
    jobs_.reap_done();
}

} // namespace mish
