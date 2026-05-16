#ifndef MINISHELL_HISTORY_H
#define MINISHELL_HISTORY_H

#include <deque>
#include <optional>
#include <string>

namespace mish {

// Command history with a fixed capacity, consecutive-duplicate suppression,
// reverse search (the Ctrl-R behavior), and optional persistence to a file.
class History {
public:
    explicit History(size_t capacity = 1000);

    void add(const std::string &line);
    size_t size() const { return entries_.size(); }
    const std::string &at(size_t i) const { return entries_.at(i); }

    // Most-recent entry whose text contains `needle`, or nullopt.
    std::optional<std::string> reverse_search(const std::string &needle) const;

    // Load from / save to a file (one command per line). Failures are silent
    // so a missing history file never blocks startup.
    void load(const std::string &path);
    void save(const std::string &path) const;

private:
    std::deque<std::string> entries_;
    size_t capacity_;
};

} // namespace mish

#endif // MINISHELL_HISTORY_H
