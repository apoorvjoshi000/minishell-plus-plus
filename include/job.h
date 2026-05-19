#ifndef MINISHELL_JOB_H
#define MINISHELL_JOB_H

#include <string>
#include <sys/types.h>
#include <vector>

namespace mish {

// One OS process inside a job (one stage of a pipeline).
struct Process {
    pid_t pid = 0;
    bool completed = false;
    bool stopped = false;
    int status = 0; // raw wait() status once completed
};

enum class JobState { Running, Stopped, Done };

// A job is a pipeline launched under a single process group, so the
// terminal and signals can be steered at the whole group at once.
struct Job {
    int id = 0;          // shell-visible job number, e.g. [1]
    pid_t pgid = 0;      // process group id
    std::string command; // the text the user typed
    std::vector<Process> procs;
    bool background = false;
    bool notified = false; // already reported "Done" to the user?

    JobState state() const {
        bool all_done = true;
        for (const auto &p : procs) {
            if (!p.completed) all_done = false;
            if (p.stopped) return JobState::Stopped;
        }
        return all_done ? JobState::Done : JobState::Running;
    }

    bool is_done() const { return state() == JobState::Done; }
    bool is_stopped() const { return state() == JobState::Stopped; }
};

} // namespace mish

#endif // MINISHELL_JOB_H
