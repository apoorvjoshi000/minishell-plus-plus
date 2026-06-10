#include "parser.h"

#include "expand.h"
#include "glob.h"

#include <stdexcept>

namespace mish {

namespace {

bool is_redir(TokKind k) {
    return k == TokKind::RedirIn || k == TokKind::RedirOut ||
           k == TokKind::RedirApp || k == TokKind::RedirErr;
}

RedirKind to_redir_kind(TokKind k) {
    switch (k) {
        case TokKind::RedirIn:  return RedirKind::InFile;
        case TokKind::RedirOut: return RedirKind::OutFile;
        case TokKind::RedirApp: return RedirKind::OutAppend;
        case TokKind::RedirErr: return RedirKind::ErrFile;
        default:                throw std::runtime_error("internal: bad redir");
    }
}

} // namespace

Pipeline parse(const std::vector<Token> &tokens, const std::string &raw_line,
               int last_status) {
    Pipeline pl;
    pl.text = raw_line;
    Command cur;

    auto flush_stage = [&]() {
        if (cur.empty() && cur.redirs.empty())
            throw std::runtime_error("syntax error near '|'");
        pl.stages.push_back(std::move(cur));
        cur = Command{};
    };

    for (size_t i = 0; i < tokens.size(); ++i) {
        const Token &t = tokens[i];
        switch (t.kind) {
            case TokKind::Word: {
                // Order matches a real shell: variable + tilde expansion,
                // then pathname globbing (only on fully unquoted words).
                std::string text =
                    t.expandable ? expand_word(t.text, last_status) : t.text;
                if (t.glob_eligible) {
                    for (auto &e : glob_expand(text))
                        cur.argv.push_back(std::move(e));
                } else {
                    cur.argv.push_back(std::move(text));
                }
                break;
            }
            case TokKind::Pipe:
                flush_stage();
                break;
            case TokKind::Amp:
                if (i != tokens.size() - 1)
                    throw std::runtime_error("syntax error: '&' must be last");
                pl.background = true;
                break;
            case TokKind::Semi:
            case TokKind::AndIf:
            case TokKind::OrIf:
                throw std::runtime_error("internal: list operator must be split before parse");
            case TokKind::RedirIn:
            case TokKind::RedirOut:
            case TokKind::RedirApp:
            case TokKind::RedirErr: {
                if (i + 1 >= tokens.size() || tokens[i + 1].kind != TokKind::Word)
                    throw std::runtime_error("syntax error: expected filename after redirection");
                cur.redirs.push_back({to_redir_kind(t.kind), tokens[i + 1].text});
                ++i; // consume filename
                break;
            }
        }
        (void)is_redir;
    }

    if (!cur.empty() || !cur.redirs.empty())
        pl.stages.push_back(std::move(cur));

    // A pipeline with an empty middle stage is a syntax error; guarded above.
    return pl;
}

Pipeline parse_line(const std::string &line, int last_status) {
    return parse(tokenize(line), line, last_status);
}

std::vector<Segment> split_segments(const std::string &line) {
    auto tokens = tokenize(line);
    std::vector<Segment> out;

    std::vector<Token> cur;
    RunIf pending = RunIf::Always; // run condition for the segment in `cur`

    // Close the current segment and remember how the next one is gated. An
    // operator with no command before it is a syntax error.
    auto on_operator = [&](RunIf next_op) {
        if (cur.empty())
            throw std::runtime_error("syntax error near list operator");
        out.push_back({std::move(cur), pending});
        cur.clear();
        pending = next_op;
    };

    for (const auto &t : tokens) {
        switch (t.kind) {
            case TokKind::Semi:  on_operator(RunIf::Always); break;
            case TokKind::AndIf: on_operator(RunIf::OnSuccess); break;
            case TokKind::OrIf:  on_operator(RunIf::OnFailure); break;
            default:             cur.push_back(t); break;
        }
    }
    if (!cur.empty()) out.push_back({std::move(cur), pending});
    return out;
}

std::vector<Pipeline> parse_list(const std::string &line, int last_status) {
    std::vector<Pipeline> out;
    for (const auto &seg : split_segments(line)) {
        Pipeline pl = parse(seg.tokens, line, last_status);
        pl.run_if = seg.run_if;
        out.push_back(std::move(pl));
    }
    return out;
}

} // namespace mish
