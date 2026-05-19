#include "jobs.h"

#include <sys/wait.h>

namespace mish {

int JobTable::alloc_id() {
    // Smallest job number not currently in use.
    int id = 1;
    bool taken = true;
    while (taken) {
        taken = false;
        for (const auto &j : jobs_)
            if (j.id == id) { taken = true; ++id; break; }
    }
    return id;
}

Job &JobTable::add(pid_t pgid, const std::string &command, bool background) {
    Job j;
    j.id = alloc_id();
    j.pgid = pgid;
    j.command = command;
    j.background = background;
    jobs_.push_back(std::move(j));
    return jobs_.back();
}

Job *JobTable::by_id(int id) {
    for (auto &j : jobs_) if (j.id == id) return &j;
    return nullptr;
}

Job *JobTable::by_pgid(pid_t pgid) {
    for (auto &j : jobs_) if (j.pgid == pgid) return &j;
    return nullptr;
}

Job *JobTable::current() {
    // Prefer the most recent stopped job, else the most recent job overall.
    Job *latest = nullptr;
    Job *latest_stopped = nullptr;
    for (auto &j : jobs_) {
        latest = &j;
        if (j.is_stopped()) latest_stopped = &j;
    }
    return latest_stopped ? latest_stopped : latest;
}

Job *JobTable::record_status(pid_t pid, int status) {
    for (auto &j : jobs_) {
        for (auto &p : j.procs) {
            if (p.pid != pid) continue;
            p.status = status;
            if (WIFSTOPPED(status)) {
                p.stopped = true;
            } else if (WIFCONTINUED(status)) {
                p.stopped = false;
            } else { // exited or signaled
                p.completed = true;
                p.stopped = false;
            }
            return &j;
        }
    }
    return nullptr;
}

void JobTable::reap_done() {
    for (auto it = jobs_.begin(); it != jobs_.end();) {
        if (it->is_done())
            it = jobs_.erase(it);
        else
            ++it;
    }
    (void)next_hint_;
}

} // namespace mish
