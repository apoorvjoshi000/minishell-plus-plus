# Architecture

MiniShell++ is a POSIX shell written in C++17 against raw syscalls, plus a
Linux-only mini container runtime. This document covers the shape of the code,
the data that flows through it, and the design decisions worth defending.

## Pipeline of a command line

```
  line of text
      |
      v
  tokenize()        tokenizer.cpp   words, quotes, escapes, operators
      |                             (| < > >> 2> & ; && ||)
      v
  split_segments()  parser.cpp      split on ; && || into segments, each
      |                             tagged with a RunIf (Always/OnSuccess/
      |                             OnFailure). No expansion yet.
      v
  (per segment, at run time, gated by RunIf vs the last exit status)
      |
      v
  parse()           parser.cpp      expand $VAR / ~ then glob, and build the
      |             expand.cpp      Pipeline of Commands + Redirections
      v
  run_pipeline()    executor.cpp    apply bare VAR=value assignments, else fork
      |                             a process per stage, wire pipes and
      |                             redirections, one process group, fg or bg
      v
  job table         jobs.cpp        track process groups, states, terminal
                                    ownership for fg/bg/jobs
```

A `Pipeline` (see `command.h`) is the central data structure: a vector of
`Command` (each an `argv` plus its `Redirection`s), a `background` flag, and a
`RunIf` saying whether it runs based on the previous command's status.

Expansion happens per segment at run time, not once up front, so a variable
assigned earlier in the same line (`X=1; echo $X`) is already in scope. Order
within a word matches a shell: variable and tilde expansion first, then
pathname globbing, and only on words that were not single-quoted.

## Process model and pipes

Each pipeline stage is a separate process from `fork()`. For an N-stage
pipeline the shell creates N-1 pipes up front. Stage `i` reads from
`pipes[i-1]` and writes to `pipes[i]` via `dup2()` onto `STDIN`/`STDOUT`. The
single most important detail: **every process closes every pipe fd it does not
use**. A reader sees EOF only when all write ends are closed, so a leaked write
end in the shell would hang the last stage forever. The shell closes all pipe
fds in the parent right after forking, and each child closes them after its
`dup2()`.

Explicit redirections (`<`, `>`, `>>`, `2>`) are applied after pipe wiring, so
`cmd > file` overrides the pipe for that fd.

## Process groups, signals, and the terminal

Job control rests on three kernel ideas:

- **Process groups.** All stages of one pipeline are put in a single process
  group with `setpgid()`, set from both the parent and the child to defeat the
  fork/exec race. Signals can then be delivered to the whole group with
  `kill(-pgid, ...)`.
- **Terminal ownership.** Only one process group is the terminal's foreground
  group at a time, set with `tcsetpgrp()`. `Ctrl-C` (SIGINT) and `Ctrl-Z`
  (SIGTSTP) go to the foreground group only. The shell keeps itself in its own
  group and **ignores** SIGINT/SIGTSTP/SIGTTIN/SIGTTOU, so those keys steer the
  job, never the shell.
- **Child resets.** A forked child restores default signal dispositions before
  `execvp`, so programs respond to Ctrl-C normally.

### Reaping without races

`SIGCHLD` fires when a child exits or stops. The handler does **not** touch the
job table (a `std::list` is not async-signal-safe to mutate). It only sets a
`volatile sig_atomic_t` flag. The real work - a `waitpid(-1, WNOHANG |
WUNTRACED | WCONTINUED)` loop that updates the table and prints `Done`
notifications - runs at the top of each REPL iteration and inside
`wait_for_job`. This keeps the shell zombie-free while staying signal-safe.

A foreground job is awaited with `waitpid(-pgid, &st, WUNTRACED)`: the loop
ends when the group either finishes or stops (Ctrl-Z), at which point the shell
reclaims the terminal with `tcsetpgrp` and restores its own terminal modes.

## Globbing

`glob.cpp` is a from-scratch matcher (no libc `fnmatch`/`glob`): a backtracking
matcher for `*`, `?`, and `[...]` / `[a-z]` / `[!...]` classes, plus a directory
walk with `opendir`/`readdir`. Expansion happens in the parser, before exec, so
the launched program receives already-expanded argv - exactly like a real
shell. A pattern that matches nothing is left literal (bash's default).

## Builtins

Builtins that mutate shell state (`cd`, `export`, `exit`, `fg`, `bg`) or that
must read live state (`jobs`, `history`, `meminfo`) run in the shell process
when used alone. Inside a pipeline or with redirection a builtin runs in a
forked child instead, so `history | tail` still works.

## The free-list allocator

`allocator.cpp` is a standalone heap allocator over a single `mmap`-backed
arena: an explicit free list, first-fit placement, block splitting on
allocate, and boundary-tag coalescing on free. It is deliberately not a global
`malloc` override; instead the shell routes a ring of recent command lines
through it, and the `meminfo` builtin reports live bytes, free blocks, and
fragmentation. This makes the allocator observable and defensible without
risking the whole process on a custom malloc.

## Line editing

When stdin is a TTY, `lineedit.cpp` puts the terminal in raw mode and
implements its own editor: arrow up/down walk history, `Ctrl-R` does an
incremental reverse search, `Ctrl-A`/`Ctrl-E`/left/right move the cursor,
backspace edits, `Ctrl-C` abandons the line, `Ctrl-D` on an empty line is EOF.
Piped (non-interactive) input bypasses all of this and uses `std::getline`, so
scripts and the test harness are deterministic.

## Security builtins

- **Fork-bomb guard** (`security.cpp`): a sliding-window rate limiter on
  pipeline launches. Past the threshold (default 40 launches in 2s) new
  launches are refused, so a fork bomb cannot wedge the shell. The window logic
  takes an injectable clock and is unit-tested.
- **`lockcheck <file>`**: uses `fcntl(F_GETLK)` to report which PID, if any,
  holds an advisory lock on a file.

## crun - the container runtime (Linux only)

`container/crun.cpp` isolates a process with `clone()` and the namespace flags
`CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWNET | CLONE_NEWUTS | CLONE_NEWIPC`, caps
it with a cgroup v2 group (`memory.max`, `cpu.max`), and `pivot_root`s into a
bind-mounted rootfs with a fresh `/proc`. A sync pipe makes the child wait
until the parent has placed it in the cgroup, so the limit applies from the
first allocation. See `container/README.md`.

## Testing

- `tests/unit_tests.cpp` - pure logic (tokenizer, parser, glob matcher,
  allocator coalescing, history, fork guard).
- `tests/behavior_vs_bash.sh` - runs command lines through both MiniShell++
  and bash and diffs stdout.
- `tests/job_control_pty.py` - drives the shell through a real pseudo-terminal
  to exercise Ctrl-Z / bg / fg / Ctrl-C, which need a controlling terminal.
