#include "security.h"

#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>

namespace mish {

bool ForkGuard::allow(double now) {
    // Drop stamps older than the window, then test the rate.
    size_t live = recent_count(now);
    if (live >= max_in_window_) return false;

    stamps_[head_] = now;
    head_ = (head_ + 1) % 256;
    if (count_ < 256) ++count_;
    return true;
}

size_t ForkGuard::recent_count(double now) const {
    size_t live = 0;
    for (size_t i = 0; i < count_; ++i) {
        if (now - stamps_[i] <= window_seconds_) ++live;
    }
    return live;
}

std::string lock_report(const std::string &path) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0)
        return "lockcheck: cannot open " + path + ": " + std::strerror(errno);

    struct flock fl{};
    fl.l_type = F_WRLCK; // ask: who would block a write lock?
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0; // whole file

    std::string result;
    if (fcntl(fd, F_GETLK, &fl) < 0) {
        result = "lockcheck: F_GETLK failed: " + std::string(std::strerror(errno));
    } else if (fl.l_type == F_UNLCK) {
        result = path + ": no advisory lock held";
    } else {
        const char *kind = (fl.l_type == F_RDLCK) ? "read" : "write";
        result = path + ": " + kind + " lock held by pid " +
                 std::to_string(fl.l_pid);
    }
    close(fd);
    return result;
}

} // namespace mish
