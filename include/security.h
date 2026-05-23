#ifndef MINISHELL_SECURITY_H
#define MINISHELL_SECURITY_H

#include <cstddef>
#include <string>

namespace mish {

// Fork-bomb guard: a sliding-window rate limiter on child spawns. A fork
// bomb (:(){ :|:& };:) spawns processes exponentially; we refuse new launches
// once the spawn rate in the recent window crosses a threshold, so the shell
// stays responsive instead of wedging the machine.
class ForkGuard {
public:
    ForkGuard(size_t max_in_window = 40, double window_seconds = 2.0)
        : max_in_window_(max_in_window), window_seconds_(window_seconds) {}

    // Call right before launching a pipeline. Returns false if the launch
    // should be refused. `now` is injectable so the logic is unit-testable.
    bool allow(double now);

    size_t recent_count(double now) const;

private:
    size_t max_in_window_;
    double window_seconds_;
    // Ring of recent spawn timestamps.
    double stamps_[256] = {0};
    size_t head_ = 0;
    size_t count_ = 0;
};

// `lockcheck <file>`: report which process, if any, holds an advisory
// (fcntl) lock on the file, using F_GETLK. Returns a human-readable line.
std::string lock_report(const std::string &path);

} // namespace mish

#endif // MINISHELL_SECURITY_H
