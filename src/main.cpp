#include "parser.h"
#include "shell.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

// Entry point. With no arguments it runs the interactive REPL. With
//   minishell -c "command line"
// it runs a single command line and exits, which is handy for scripting and
// for the behavior-vs-bash test harness.
int main(int argc, char **argv) {
    mish::Shell sh;

    if (argc >= 3 && std::strcmp(argv[1], "-c") == 0) {
        try {
            for (auto &pl : mish::parse_list(argv[2]))
                if (!pl.empty()) sh.run_pipeline(pl);
        } catch (const std::exception &e) {
            std::fprintf(stderr, "minishell: %s\n", e.what());
            return 2;
        }
        return sh.last_status();
    }

    return sh.repl();
}
