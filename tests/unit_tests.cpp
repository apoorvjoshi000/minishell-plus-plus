// Tiny dependency-free test harness for the shell's pure logic
// (tokenizer, parser, globbing, allocator, history). Process-level
// behavior (pipes, signals, job control) is covered by the
// behavior_vs_bash.sh harness instead, since it needs a real terminal.

#include "allocator.h"
#include "expand.h"
#include "glob.h"
#include "history.h"
#include "parser.h"
#include "security.h"
#include "tokenizer.h"

#include <cstdlib>

#include <cstdio>
#include <cstdlib>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);\
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

using namespace mish;

static void test_tokenizer() {
    auto t = tokenize("ls -l | grep .cpp");
    CHECK(t.size() == 5);
    CHECK(t[0].kind == TokKind::Word && t[0].text == "ls");
    CHECK(t[2].kind == TokKind::Pipe);
    CHECK(t[3].text == "grep");

    auto q = tokenize("echo 'hello world' \"a b\"");
    CHECK(q.size() == 3);
    CHECK(q[1].text == "hello world" && q[1].glob_eligible == false);
    CHECK(q[2].text == "a b");

    auto r = tokenize("cat <in >out 2>err >>app");
    CHECK(r[1].kind == TokKind::RedirIn);
    CHECK(r[3].kind == TokKind::RedirOut);
    CHECK(r[5].kind == TokKind::RedirErr);
    CHECK(r[7].kind == TokKind::RedirApp);

    auto e = tokenize("echo a\\ b");
    CHECK(e.size() == 2 && e[1].text == "a b");

    bool threw = false;
    try { tokenize("echo 'unterminated"); } catch (...) { threw = true; }
    CHECK(threw);
}

static void test_parser() {
    Pipeline p = parse_line("ls -l | grep x | wc -l");
    CHECK(p.stages.size() == 3);
    CHECK(p.stages[0].argv.size() == 2);
    CHECK(p.stages[2].argv[0] == "wc");
    CHECK(p.background == false);

    Pipeline bg = parse_line("sleep 100 &");
    CHECK(bg.background == true);
    CHECK(bg.stages.size() == 1);

    Pipeline rd = parse_line("sort <in.txt >out.txt");
    CHECK(rd.stages[0].redirs.size() == 2);
    CHECK(rd.stages[0].redirs[0].kind == RedirKind::InFile);
    CHECK(rd.stages[0].redirs[1].kind == RedirKind::OutFile);

    bool threw = false;
    try { parse_line("| ls"); } catch (...) { threw = true; }
    CHECK(threw);

    threw = false;
    try { parse_line("ls >"); } catch (...) { threw = true; }
    CHECK(threw);
}

static void test_glob_match() {
    CHECK(glob_match("*.cpp", "main.cpp"));
    CHECK(!glob_match("*.cpp", "main.h"));
    CHECK(glob_match("a?c", "abc"));
    CHECK(!glob_match("a?c", "ac"));
    CHECK(glob_match("[abc]x", "bx"));
    CHECK(!glob_match("[abc]x", "dx"));
    CHECK(glob_match("[a-z]9", "f9"));
    CHECK(glob_match("[!0-9]", "a"));
    CHECK(!glob_match("[!0-9]", "5"));
    CHECK(glob_match("*", "anything"));
    CHECK(glob_match("f*o*bar", "fooXXbar"));
    CHECK(!has_glob_meta("plain"));
    CHECK(has_glob_meta("*.txt"));
}

static void test_allocator() {
    FreeListAllocator a(64 * 1024);
    void *p1 = a.allocate(100);
    void *p2 = a.allocate(200);
    void *p3 = a.allocate(50);
    CHECK(p1 && p2 && p3);
    CHECK(p1 != p2 && p2 != p3);

    AllocStats before = a.stats();
    CHECK(before.live_bytes >= 350);

    // Free the middle, then the neighbors, forcing coalescing.
    a.deallocate(p1);
    a.deallocate(p3);
    size_t frags_before = a.stats().free_blocks;
    a.deallocate(p2);
    size_t frags_after = a.stats().free_blocks;
    CHECK(frags_after < frags_before); // coalescing merged neighbors

    // After freeing everything the arena should be one free block again.
    CHECK(a.stats().live_bytes == 0);
}

static void test_history() {
    History h(5);
    h.add("one");
    h.add("two");
    h.add("two"); // consecutive dup ignored
    h.add("three");
    CHECK(h.size() == 3);
    CHECK(h.at(0) == "one");
    CHECK(h.at(2) == "three");

    auto found = h.reverse_search("tw");
    CHECK(found.has_value() && *found == "two");

    auto missing = h.reverse_search("zzz");
    CHECK(!missing.has_value());

    // Capacity cap keeps the most recent entries.
    History c(2);
    c.add("a"); c.add("b"); c.add("c");
    CHECK(c.size() == 2);
    CHECK(c.at(0) == "b" && c.at(1) == "c");
}

static void test_expand() {
    setenv("MISH_TESTVAR", "world", 1);
    CHECK(expand_word("hello", 0) == "hello");
    CHECK(expand_word("$MISH_TESTVAR", 0) == "world");
    CHECK(expand_word("${MISH_TESTVAR}!", 0) == "world!");
    CHECK(expand_word("pre$MISH_TESTVAR.post", 0) == "preworld.post");
    CHECK(expand_word("$?", 42) == "42");
    CHECK(expand_word("undef_$MISH_UNDEFINED_X", 0) == "undef_"); // undefined -> empty
    CHECK(expand_word("100$", 0) == "100$");                      // trailing $ literal
    CHECK(expand_word("a$5b", 0) == "a$5b");                      // $ before non-name literal

    const char *home = getenv("HOME");
    if (home) {
        CHECK(expand_word("~", 0) == std::string(home));
        CHECK(expand_word("~/x", 0) == std::string(home) + "/x");
    }
    CHECK(expand_word("a~b", 0) == "a~b"); // ~ only special at the start
}

static void test_parse_list_operators() {
    // ';' -> Always, '&&' -> OnSuccess, '||' -> OnFailure.
    auto list = parse_list("echo a && echo b || echo c ; echo d");
    CHECK(list.size() == 4);
    CHECK(list[0].run_if == RunIf::Always);
    CHECK(list[1].run_if == RunIf::OnSuccess);
    CHECK(list[2].run_if == RunIf::OnFailure);
    CHECK(list[3].run_if == RunIf::Always);

    // Single quotes suppress expansion; double quotes do not.
    setenv("MISH_TESTVAR", "world", 1);
    auto dq = parse_line("echo \"$MISH_TESTVAR\"");
    CHECK(dq.stages[0].argv[1] == "world");
    auto sq = parse_line("echo '$MISH_TESTVAR'");
    CHECK(sq.stages[0].argv[1] == "$MISH_TESTVAR");

    bool threw = false;
    try { parse_list("&& echo x"); } catch (...) { threw = true; }
    CHECK(threw);
}

static void test_fork_guard() {
    // Allow up to 5 launches in a 1-second window.
    ForkGuard g(5, 1.0);
    double t = 100.0;
    for (int i = 0; i < 5; ++i) CHECK(g.allow(t)); // first 5 ok
    CHECK(!g.allow(t));                             // 6th in-window refused
    CHECK(g.recent_count(t) == 5);

    // After the window slides past, launches are allowed again.
    CHECK(g.allow(t + 2.0));
    CHECK(g.recent_count(t + 2.0) == 1);
}

int main() {
    test_tokenizer();
    test_parser();
    test_glob_match();
    test_allocator();
    test_history();
    test_expand();
    test_parse_list_operators();
    test_fork_guard();

    std::printf("unit tests: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
