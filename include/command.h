#ifndef MINISHELL_COMMAND_H
#define MINISHELL_COMMAND_H

#include <string>
#include <vector>

namespace mish {

// Where a single redirection sends a file descriptor.
enum class RedirKind {
    InFile,    //  < file        stdin from file
    OutFile,   //  > file        stdout truncate
    OutAppend, //  >> file       stdout append
    ErrFile,   //  2> file       stderr truncate
};

struct Redirection {
    RedirKind kind;
    std::string target; // filename
};

// One stage of a pipeline: a program plus its arguments and redirections.
struct Command {
    std::vector<std::string> argv;
    std::vector<Redirection> redirs;

    bool empty() const { return argv.empty(); }
};

// How a pipeline relates to the one before it in a list:
//   Always    - first pipeline, or after ';'
//   OnSuccess - after '&&', run only if the previous exited 0
//   OnFailure - after '||', run only if the previous exited non-zero
enum class RunIf { Always, OnSuccess, OnFailure };

// A full pipeline: cmd | cmd | ... optionally ending in '&'.
struct Pipeline {
    std::vector<Command> stages;
    bool background = false;
    RunIf run_if = RunIf::Always;
    // The text the user typed, kept for the jobs table / history.
    std::string text;

    bool empty() const { return stages.empty(); }
};

} // namespace mish

#endif // MINISHELL_COMMAND_H
