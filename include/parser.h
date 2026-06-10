#ifndef MINISHELL_PARSER_H
#define MINISHELL_PARSER_H

#include "command.h"
#include "tokenizer.h"

#include <string>
#include <vector>

namespace mish {

// One element of a command list: the tokens of a single pipeline plus how it
// should run relative to the previous one. Splitting is done without
// expansion so that expansion can happen at run time (after earlier
// assignments in the same line have taken effect).
struct Segment {
    std::vector<Token> tokens;
    RunIf run_if = RunIf::Always;
};

// Tokenize a line and split it on ';', '&&', '||' into segments. No
// expansion happens here. Throws on a dangling operator.
std::vector<Segment> split_segments(const std::string &line);

// Build a single Pipeline from a token stream (no ';' / '&&' / '||'). Applies
// variable, tilde, and glob expansion to words. Throws std::runtime_error on a
// syntax error (e.g. "| ls", "ls >", two pipes in a row). last_status feeds $?.
Pipeline parse(const std::vector<Token> &tokens, const std::string &raw_line,
               int last_status = 0);

// Convenience: tokenize + parse one pipeline. Used by the unit tests.
Pipeline parse_line(const std::string &line, int last_status = 0);

// Parse a full line into the sequence of pipelines separated by ';', '&&',
// '||'. Each pipeline records how it should run relative to the previous one
// (RunIf). Throws on a syntax error in any segment.
std::vector<Pipeline> parse_list(const std::string &line, int last_status = 0);

} // namespace mish

#endif // MINISHELL_PARSER_H
