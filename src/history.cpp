#include "history.h"

#include <fstream>

namespace mish {

History::History(size_t capacity) : capacity_(capacity == 0 ? 1 : capacity) {}

void History::add(const std::string &line) {
    if (line.empty()) return;
    if (!entries_.empty() && entries_.back() == line) return; // skip dup
    entries_.push_back(line);
    while (entries_.size() > capacity_) entries_.pop_front();
}

std::optional<std::string> History::reverse_search(const std::string &needle) const {
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (it->find(needle) != std::string::npos) return *it;
    }
    return std::nullopt;
}

void History::load(const std::string &path) {
    std::ifstream in(path);
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) add(line);
}

void History::save(const std::string &path) const {
    std::ofstream out(path, std::ios::trunc);
    if (!out) return;
    for (const auto &e : entries_) out << e << '\n';
}

} // namespace mish
