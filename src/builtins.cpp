#include "builtins.h"

#include "security.h"
#include "shell.h"

#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

namespace mish {

namespace {

const std::set<std::string> kBuiltins = {
    "cd", "pwd", "exit", "export", "history",
    "jobs", "fg", "bg", "meminfo", "lockcheck", "help",
};

const std::set<std::string> kParentOnly = {"cd", "export", "exit", "fg", "bg"};

int bi_cd(const Command &cmd) {
    const char *dir;
    std::string target;
    if (cmd.argv.size() < 2) {
        const char *home = getenv("HOME");
        dir = home ? home : "/";
    } else {
        target = cmd.argv[1];
        dir = target.c_str();
    }
    if (chdir(dir) != 0) {
        std::fprintf(stderr, "cd: %s: %s\n", dir, std::strerror(errno));
        return 1;
    }
    // Keep PWD in sync so child processes inherit the right value.
    char buf[4096];
    if (getcwd(buf, sizeof(buf))) setenv("PWD", buf, 1);
    return 0;
}

int bi_pwd() {
    char buf[4096];
    if (!getcwd(buf, sizeof(buf))) { std::perror("pwd"); return 1; }
    std::printf("%s\n", buf);
    return 0;
}

int bi_export(const Command &cmd) {
    // export NAME=value  (and plain `export` lists nothing fancy here)
    for (size_t i = 1; i < cmd.argv.size(); ++i) {
        const std::string &a = cmd.argv[i];
        auto eq = a.find('=');
        if (eq == std::string::npos) continue;
        setenv(a.substr(0, eq).c_str(), a.substr(eq + 1).c_str(), 1);
    }
    return 0;
}

int bi_history(Shell &sh, const Command &cmd) {
    size_t limit = sh.history().size();
    if (cmd.argv.size() >= 2) {
        long n = std::strtol(cmd.argv[1].c_str(), nullptr, 10);
        if (n > 0 && (size_t)n < limit) limit = (size_t)n;
    }
    size_t start = sh.history().size() - limit;
    for (size_t i = start; i < sh.history().size(); ++i)
        std::printf("%5zu  %s\n", i + 1, sh.history().at(i).c_str());
    return 0;
}

int bi_jobs(Shell &sh) {
    for (const auto &j : sh.jobs().jobs()) {
        const char *st = j.is_stopped() ? "Stopped"
                       : j.is_done()    ? "Done"
                                        : "Running";
        std::printf("[%d]  %-8s %s\n", j.id, st, j.command.c_str());
    }
    return 0;
}

int bi_meminfo(Shell &sh) {
    AllocStats s = sh.arena().stats();
    double frag = s.free_bytes ? 1.0 - (double)s.largest_free / (double)s.free_bytes
                               : 0.0;
    std::printf("arena:        %zu bytes\n", s.arena_bytes);
    std::printf("live:         %zu bytes\n", s.live_bytes);
    std::printf("free:         %zu bytes in %zu block(s)\n", s.free_bytes,
                s.free_blocks);
    std::printf("largest free: %zu bytes\n", s.largest_free);
    std::printf("fragmentation:%.1f%% (1 - largest_free/free)\n", frag * 100.0);
    std::printf("calls:        %zu alloc, %zu free\n", s.allocations, s.frees);
    return 0;
}

int bi_lockcheck(const Command &cmd) {
    if (cmd.argv.size() < 2) {
        std::fprintf(stderr, "usage: lockcheck <file>\n");
        return 1;
    }
    std::printf("%s\n", lock_report(cmd.argv[1]).c_str());
    return 0;
}

int bi_help() {
    std::printf(
        "minishell builtins:\n"
        "  cd [dir]        change directory\n"
        "  pwd             print working directory\n"
        "  export N=V      set an environment variable\n"
        "  history [n]     show command history\n"
        "  jobs            list active jobs\n"
        "  fg [%%id]        resume a job in the foreground\n"
        "  bg [%%id]        resume a stopped job in the background\n"
        "  meminfo         free-list allocator statistics\n"
        "  lockcheck FILE  who holds an advisory lock on FILE\n"
        "  exit [n]        leave the shell\n");
    return 0;
}

// Parse a "%n" or "n" job spec; defaults to the current job.
Job *resolve_job(Shell &sh, const Command &cmd) {
    if (cmd.argv.size() < 2) return sh.jobs().current();
    std::string s = cmd.argv[1];
    if (!s.empty() && s[0] == '%') s = s.substr(1);
    int id = std::atoi(s.c_str());
    return sh.jobs().by_id(id);
}

int bi_fg(Shell &sh, const Command &cmd) {
    Job *j = resolve_job(sh, cmd);
    if (!j) { std::fprintf(stderr, "fg: no such job\n"); return 1; }
    std::printf("%s\n", j->command.c_str());
    sh.put_job_foreground(*j, true);
    sh.jobs().reap_done();
    return sh.last_status();
}

int bi_bg(Shell &sh, const Command &cmd) {
    Job *j = resolve_job(sh, cmd);
    if (!j) { std::fprintf(stderr, "bg: no such job\n"); return 1; }
    std::printf("[%d] %s &\n", j->id, j->command.c_str());
    sh.put_job_background(*j, true);
    return 0;
}

int bi_exit(Shell &sh, const Command &cmd) {
    sh.should_exit() = true;
    return cmd.argv.size() >= 2 ? std::atoi(cmd.argv[1].c_str())
                                : sh.last_status();
}

} // namespace

bool is_builtin(const std::string &name) {
    return kBuiltins.count(name) > 0;
}

bool is_parent_only_builtin(const std::string &name) {
    return kParentOnly.count(name) > 0;
}

int run_builtin(Shell &sh, const Command &cmd) {
    const std::string &name = cmd.argv[0];
    if (name == "cd") return bi_cd(cmd);
    if (name == "pwd") return bi_pwd();
    if (name == "export") return bi_export(cmd);
    if (name == "history") return bi_history(sh, cmd);
    if (name == "jobs") return bi_jobs(sh);
    if (name == "fg") return bi_fg(sh, cmd);
    if (name == "bg") return bi_bg(sh, cmd);
    if (name == "meminfo") return bi_meminfo(sh);
    if (name == "lockcheck") return bi_lockcheck(cmd);
    if (name == "help") return bi_help();
    if (name == "exit") return bi_exit(sh, cmd);
    std::fprintf(stderr, "minishell: %s: not a builtin\n", name.c_str());
    return 1;
}

} // namespace mish
