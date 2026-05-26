#ifndef MINISHELL_PARSER_H
#define MINISHELL_PARSER_H

#include "command.h"
#include "tokenizer.h"

#include <string>
#include <vector>

namespace mish {

// Build a single Pipeline from a token stream (no ';'). Applies glob
// expansion to glob-eligible words. Throws std::runtime_error on a syntax
// error (e.g. "| ls", "ls >", two pipes in a row).
Pipeline parse(const std::vector<Token> &tokens, const std::string &raw_line);

// Convenience: tokenize + parse one pipeline. Used by the unit tests.
Pipeline parse_line(const std::string &line);

// Parse a full line into the sequence of pipelines separated by ';'.
// Each runs in order. Throws on a syntax error in any segment.
std::vector<Pipeline> parse_list(const std::string &line);

} // namespace mish

#endif // MINISHELL_PARSER_H
