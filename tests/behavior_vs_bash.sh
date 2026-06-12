#!/usr/bin/env bash
# Behavior harness: run a fixed set of command lines through both minishell
# (-c mode) and bash, and assert the stdout matches. This is how we claim
# "behaves like bash" honestly - it is checked, not asserted.
#
# Usage: behavior_vs_bash.sh /path/to/minishell

set -u
MISH="${1:-./bin/minishell}"
BASH_BIN="$(command -v bash)"

if [ ! -x "$MISH" ]; then
    echo "behavior: minishell binary not found at $MISH" >&2
    exit 1
fi
# Resolve to an absolute path: the checks cd into a scratch dir to run.
case "$MISH" in
    /*) ;;
    *) MISH="$(cd "$(dirname "$MISH")" && pwd)/$(basename "$MISH")" ;;
esac

pass=0
fail=0
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# Seed a few files for redirection / glob cases.
( cd "$tmp" && printf 'alpha\nbeta\ngamma\n' > data.txt \
    && touch one.cpp two.cpp three.hpp )

check() {
    local desc="$1"; shift
    local line="$1"; shift
    local got want
    got="$(cd "$tmp" && "$MISH" -c "$line" 2>/dev/null)"
    want="$(cd "$tmp" && "$BASH_BIN" -c "$line" 2>/dev/null)"
    if [ "$got" = "$want" ]; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        echo "FAIL [$desc]: $line" >&2
        echo "   minishell: [$got]" >&2
        echo "   bash:      [$want]" >&2
    fi
}

check "echo"            'echo hello world'
check "pipe2"           'echo hello | tr a-z A-Z'
check "pipe3"           'printf "a\nb\nc\n" | cat | wc -l'
check "pipe4"           'cat data.txt | sort | uniq | wc -l'
check "redir-in"        'wc -l < data.txt'
check "redir-out"       'echo saved > out.txt; cat out.txt'
check "redir-append"    'echo a > ap.txt; echo b >> ap.txt; cat ap.txt'
check "glob-star"       'echo *.cpp'
check "glob-class"      'echo [ot]*.cpp'
check "glob-q"          'echo ???.cpp'
check "glob-nomatch"    'echo nope-*.zzz'
check "quotes-single"   "echo 'a   b   c'"
check "quotes-double"   'echo "x  y"'
check "escape"          'echo a\ b'
check "pipe-grep"       'printf "x.cpp\ny.h\nz.cpp\n" | grep cpp | wc -l'
check "sort-pipe"       'cat data.txt | sort -r'
check "head-tail"       'printf "1\n2\n3\n4\n5\n" | head -3 | tail -1'
check "semicolon"       'echo first; echo second'
check "semi-redir"      'echo saved > out.txt; cat out.txt'
check "and-success"     'true && echo ran'
check "and-skip"        'false && echo nope'
check "or-success"      'true || echo nope'
check "or-runs"         'false || echo recovered'
check "and-or-chain"    'false && echo a || echo b'
check "var-expand"      'X=hi; echo $X'
check "var-braces"      'X=abc; echo ${X}def'
check "var-in-dquotes"  'X=hi; echo "value is $X"'
check "var-in-squotes"  "echo '\$X stays literal'"
check "exit-status-var" 'false; echo $?'

echo "behavior vs bash: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
