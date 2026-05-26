#include "parser.h"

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

Pipeline parse(const std::vector<Token> &tokens, const std::string &raw_line) {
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
                if (t.glob_eligible) {
                    auto expanded = glob_expand(t.text);
                    for (auto &e : expanded) cur.argv.push_back(std::move(e));
                } else {
                    cur.argv.push_back(t.text);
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
                throw std::runtime_error("internal: ';' must be split before parse");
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

Pipeline parse_line(const std::string &line) {
    return parse(tokenize(line), line);
}

std::vector<Pipeline> parse_list(const std::string &line) {
    auto tokens = tokenize(line);
    std::vector<Pipeline> out;

    std::vector<Token> segment;
    auto flush = [&]() {
        if (segment.empty()) return;
        out.push_back(parse(segment, line));
        segment.clear();
    };

    for (const auto &t : tokens) {
        if (t.kind == TokKind::Semi) flush();
        else segment.push_back(t);
    }
    flush();
    return out;
}

} // namespace mish
