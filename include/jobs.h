#ifndef MINISHELL_JOBS_H
#define MINISHELL_JOBS_H

#include "job.h"

#include <list>

namespace mish {

// Bookkeeping for all active jobs. Job numbers are assigned smallest-free
// so that, like bash, finished low numbers get reused.
class JobTable {
public:
    Job &add(pid_t pgid, const std::string &command, bool background);

    Job *by_id(int id);
    Job *by_pgid(pid_t pgid);
    Job *current(); // most recently referenced stopped/running job

    // Apply a waitpid() result to whichever process owns `pid`.
    // Returns the owning job, or nullptr if pid is unknown.
    Job *record_status(pid_t pid, int status);

    // Drop finished jobs from the table.
    void reap_done();

    std::list<Job> &jobs() { return jobs_; }
    bool empty() const { return jobs_.empty(); }

private:
    std::list<Job> jobs_;
    int next_hint_ = 1;
    int alloc_id();
};

} // namespace mish

#endif // MINISHELL_JOBS_H
