#ifndef MINISHELL_LINEEDIT_H
#define MINISHELL_LINEEDIT_H

#include <string>

namespace mish {

class History;

// Raw-mode single-line editor: arrow up/down walk history, Ctrl-R does an
// incremental reverse search, Ctrl-A/Ctrl-E jump to ends, backspace edits,
// Ctrl-D on an empty line signals EOF. Used only when stdin is a TTY; piped
// input falls back to std::getline in the shell.
class LineEditor {
public:
    LineEditor(int fd, History &hist) : fd_(fd), hist_(hist) {}

    // Reads one line into `out`. Returns false on EOF (Ctrl-D / closed input).
    bool read_line(const std::string &prompt, std::string &out);

private:
    int fd_;
    History &hist_;

    void refresh(const std::string &prompt, const std::string &buf, size_t cur);
    bool reverse_search(const std::string &prompt, std::string &buf, size_t &cur);
};

} // namespace mish

#endif // MINISHELL_LINEEDIT_H
