#include "lineedit.h"

#include "history.h"

#include <termios.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

namespace mish {

namespace {

void write_str(int fd, const std::string &s) {
    ssize_t r = write(fd, s.data(), s.size());
    (void)r;
}

// RAII raw-mode guard: disables canonical mode and echo for the duration of
// one line read, then restores the previous terminal settings.
struct RawMode {
    int fd;
    struct termios saved{};
    bool ok = false;
    explicit RawMode(int f) : fd(f) {
        if (tcgetattr(fd, &saved) == 0) {
            struct termios raw = saved;
            raw.c_lflag &= ~(ICANON | ECHO);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            ok = (tcsetattr(fd, TCSANOW, &raw) == 0);
        }
    }
    ~RawMode() { if (ok) tcsetattr(fd, TCSANOW, &saved); }
};

} // namespace

void LineEditor::refresh(const std::string &prompt, const std::string &buf,
                         size_t cur) {
    // Carriage return, clear line, redraw prompt + buffer, reposition cursor.
    std::string out = "\r\x1b[K" + prompt + buf;
    write_str(fd_, out);
    // Move cursor left if it is not at the end of the buffer.
    if (cur < buf.size()) {
        std::string back = "\x1b[" + std::to_string(buf.size() - cur) + "D";
        write_str(fd_, back);
    }
}

bool LineEditor::reverse_search(const std::string &prompt, std::string &buf,
                                size_t &cur) {
    std::string needle;
    while (true) {
        std::string match;
        auto found = hist_.reverse_search(needle);
        if (found) match = *found;
        std::string disp = "(reverse-i-search)`" + needle + "': " + match;
        write_str(fd_, "\r\x1b[K" + disp);

        char c;
        if (read(fd_, &c, 1) != 1) return false;
        if (c == '\r' || c == '\n') {        // accept
            buf = match; cur = buf.size();
            refresh(prompt, buf, cur);
            return true;
        } else if (c == 7 || c == 27) {       // Ctrl-G / Esc: cancel
            refresh(prompt, buf, cur);
            return true;
        } else if (c == 127 || c == 8) {      // backspace
            if (!needle.empty()) needle.pop_back();
        } else if (c == 18) {                 // Ctrl-R again: keep searching
            // (single-match simplification: re-show the same best match)
        } else if (c >= 32) {
            needle.push_back(c);
        }
    }
}

bool LineEditor::read_line(const std::string &prompt, std::string &out) {
    RawMode raw(fd_);
    if (!raw.ok) return false; // not a usable TTY

    std::string buf;
    size_t cur = 0;
    long hist_idx = (long)hist_.size(); // one past the end = the live buffer
    std::string saved_live;

    refresh(prompt, buf, cur);

    while (true) {
        char c;
        ssize_t n = read(fd_, &c, 1);
        if (n <= 0) {
            if (buf.empty()) return false; // EOF
            break;
        }

        if (c == '\r' || c == '\n') {
            write_str(fd_, "\r\n");
            break;
        } else if (c == 4) {                 // Ctrl-D
            if (buf.empty()) return false;
        } else if (c == 3) {                 // Ctrl-C: abandon line
            buf.clear(); cur = 0;
            write_str(fd_, "^C\r\n");
            refresh(prompt, buf, cur);
        } else if (c == 1) {                 // Ctrl-A
            cur = 0; refresh(prompt, buf, cur);
        } else if (c == 5) {                 // Ctrl-E
            cur = buf.size(); refresh(prompt, buf, cur);
        } else if (c == 18) {                // Ctrl-R reverse search
            reverse_search(prompt, buf, cur);
        } else if (c == 127 || c == 8) {     // backspace
            if (cur > 0) { buf.erase(cur - 1, 1); --cur; refresh(prompt, buf, cur); }
        } else if (c == 27) {                // escape sequence (arrows)
            char seq[2];
            if (read(fd_, &seq[0], 1) != 1) continue;
            if (read(fd_, &seq[1], 1) != 1) continue;
            if (seq[0] == '[') {
                if (seq[1] == 'A') {         // up: older history
                    if (hist_idx > 0) {
                        if (hist_idx == (long)hist_.size()) saved_live = buf;
                        --hist_idx;
                        buf = hist_.at(hist_idx); cur = buf.size();
                        refresh(prompt, buf, cur);
                    }
                } else if (seq[1] == 'B') {  // down: newer history
                    if (hist_idx < (long)hist_.size()) {
                        ++hist_idx;
                        buf = (hist_idx == (long)hist_.size()) ? saved_live
                                                               : hist_.at(hist_idx);
                        cur = buf.size();
                        refresh(prompt, buf, cur);
                    }
                } else if (seq[1] == 'C') {  // right
                    if (cur < buf.size()) { ++cur; refresh(prompt, buf, cur); }
                } else if (seq[1] == 'D') {  // left
                    if (cur > 0) { --cur; refresh(prompt, buf, cur); }
                }
            }
        } else if (c >= 32) {                // printable
            buf.insert(buf.begin() + cur, c);
            ++cur;
            refresh(prompt, buf, cur);
        }
    }

    out = buf;
    return true;
}

} // namespace mish
