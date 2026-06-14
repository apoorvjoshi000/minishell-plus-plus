# MiniShell++

A Unix shell built from scratch in C++17 on raw syscalls, with full job
control, plus a from-scratch Linux container runtime that isolates a process
the way Docker does at the kernel level.

No shell framework, no readline, no libc `glob`, no container library. The
operating-system machinery, parsing, process groups, signal handling, the
allocator, globbing, line editing, namespaces, cgroups, is all written by hand
and tested against the real thing.

[![CI](https://github.com/apoorvjoshi000/minishell-plus-plus/actions/workflows/ci.yml/badge.svg)](https://github.com/apoorvjoshi000/minishell-plus-plus/actions/workflows/ci.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-blue)
![Dependencies: none](https://img.shields.io/badge/dependencies-none-success)
![License: MIT](https://img.shields.io/badge/License-MIT-green)

![MiniShell++ demo](docs/demo.gif)

*Recorded from the real binary: pipelines and globbing, Ctrl-Z suspend then
`bg`, the shell surviving, and the custom allocator's `meminfo`. Regenerate
with `python3 scripts/make_demo_gif.py`.*

## Results

Every number below is measured and reproducible (machine specs and commands in
[docs/PERF_REPORT.md](docs/PERF_REPORT.md)).

| What | Result | How it is verified |
|------|--------|--------------------|
| Matches bash | **29 / 29** command lines (pipes 4 deep, redirection, globbing, quoting, `;`, `&&`/`\|\|`, `$VAR`) produce byte-identical stdout | diff harness vs `bash` |
| Job control | Ctrl-Z suspend, `bg`, `fg`, and Ctrl-C that kills only the foreground job | **driven through a real pseudo-terminal**, not asserted |
| No leaks | **0 zombie processes** after 200 background jobs | signal-safe deferred reaper |
| Container isolation | contained process is **PID 1** with its own hostname, sees only itself | `crun` + Linux namespaces |
| Memory cap | 256 MiB hog **OOM-killed by the kernel at a 32 MiB cap** | `crun` + cgroups v2 |
| Pipeline latency | **0.14 ms** per 4-stage pipeline (fork + exec + pipe + wait) | benchmarked on Apple M1 |
| Allocator | coalescing collapses **101 free blocks to 1** | unit test + `meminfo` |
| Fork-bomb guard | refused **20 of 60** rapid launches without wedging | rate-limited launcher |
| Tests | **77 unit checks**, behavior suite, and the container demo all green in CI | GitHub Actions |

## The problem it solves

A shell is the program between you and the operating system: it turns a line of
text into the right sequence of `fork`, `exec`, `pipe`, `dup2`, and signal
calls and then manages the processes that result. Two parts of that are easy to
get subtly wrong, and this project gets both right and proves it.

**Job control.** Why does Ctrl-C kill the running command but not the shell?
How does a suspended job move to the background and keep running? *e.g.* start
`sleep 30`, press Ctrl-Z and it suspends, type `bg` and it resumes detached,
type `fg` and it comes back, and Ctrl-C on a foreground job never takes the
shell down with it. That comes from process groups, `tcsetpgrp`, and careful
signal handling, verified here by driving the shell through a real
pseudo-terminal.

**What a container actually is.** A Docker container is not a virtual machine;
it is an ordinary process the kernel has been told to view in isolation. The
bundled `crun` shows it: *e.g.* `crun run ./rootfs -- /cinit` starts a process
that sees itself as PID 1, has its own hostname, cannot see the host's other
processes or filesystem, and is OOM-killed the instant it crosses a 32 MiB
memory cap, using Linux namespaces, cgroups v2, and `pivot_root` directly.

## What it does

**Shell (native on macOS and Linux)**

- Pipelines of arbitrary length: `ls -l | grep .cpp | wc -l`
- Redirection: `>`, `>>`, `<`, `2>`
- Background jobs (`cmd &`) and full job control: `jobs`, `fg`, `bg`, Ctrl-Z,
  Ctrl-C
- Globbing: `*`, `?`, `[a-z]`, `[!...]` (own matcher)
- Variable and tilde expansion: `$VAR`, `${VAR}`, `$?`, `$$`, `~`, and bare
  `VAR=value` assignments (single quotes stay literal, double quotes expand)
- Command lists and conditionals: `a ; b`, `a && b`, `a || b`
- Command history with arrow-key recall and Ctrl-R reverse search
- Builtins: `cd`, `pwd`, `export`, `history`, `jobs`, `fg`, `bg`, `meminfo`,
  `lockcheck`, `help`, `exit`
- Security builtins: a fork-bomb rate guard and `lockcheck` (who holds a file
  lock, via `fcntl`)
- A custom free-list allocator the shell uses, inspectable with `meminfo`

**crun container runtime (Linux only)**

- Namespaces via `clone()`: PID, mount, network, UTS, IPC
- cgroups v2 memory and CPU caps
- `pivot_root` into an isolated rootfs with a fresh `/proc`

## Architecture

```
  text -> tokenize -> split on ; && || -> per segment: parse -> run_pipeline
            |              |                    |                    |
        words/ops      run conditions      expand $VAR/~,        fork/exec,
        quotes         (RunIf)             then glob, then       pipe/dup2,
                                           build the pipeline    job control
```

Segments are expanded just before they run, so `X=1; echo $X` sees `X`.

| Component | File | Role |
|-----------|------|------|
| Tokenizer | `src/tokenizer.cpp` | quotes, escapes, operators |
| Parser | `src/parser.cpp` | segments, pipelines, redirections, `&&`/`\|\|` |
| Expansion | `src/expand.cpp` | `$VAR`, `${VAR}`, `$?`, `$$`, `~` |
| Glob matcher | `src/glob.cpp` | from-scratch `*` `?` `[...]` |
| Executor | `src/executor.cpp` | fork/exec, pipes, redirection, waiting |
| Jobs | `src/jobs.cpp` | job table, process groups, states |
| Signals | `src/signals.cpp` | shell dispositions, deferred SIGCHLD |
| Builtins | `src/builtins.cpp` | cd, jobs, fg/bg, meminfo, ... |
| Allocator | `src/allocator.cpp` | free-list + first-fit + coalescing |
| Line editor | `src/lineedit.cpp` | raw-mode editing, history, Ctrl-R |
| Security | `src/security.cpp` | fork-bomb guard, lockcheck |
| Container runtime | `container/crun.cpp` | namespaces, cgroups, pivot_root |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the design and the
reasoning behind it.

## Build and run

```bash
make            # builds bin/minishell
make run        # build and start the shell
```

```text
mish> ls -l | grep .cpp | wc -l
mish> sleep 100 &            # background; prints [1] <pid>
mish> jobs                   # [1]  Running  sleep 100 &
mish> sleep 50               # foreground
^Z                           # suspends it
mish> bg                     # resume in background
mish> fg                     # bring back to foreground
^C                           # kills the job, not the shell
mish> echo src/*.cpp         # globbing
mish> history | tail
mish> meminfo                # custom allocator stats
```

The container runtime is Linux-only:

```bash
cd container && ./demo.sh          # on Linux, as root
cd container && ./run_in_docker.sh # on macOS via Docker/Colima
```

## Tests

```bash
make test         # unit tests + behavior-vs-bash harness
make test-jobctl  # interactive job control over a pty
make test-all     # everything
```

CI runs the build, the unit and behavior tests, the pty job-control test, and
the full container demo on every push. See
[docs/PERF_REPORT.md](docs/PERF_REPORT.md) for measured numbers and how to
reproduce them.

## Notes

- The shell is POSIX and runs natively on macOS and Linux. `crun` uses Linux
  kernel features (namespaces, cgroups v2, `pivot_root`), so it is built and
  demonstrated on Linux; on macOS it compiles to a message pointing to the
  Linux instructions.
- C++17 and the standard library only - no external dependencies.

## License

MIT - see [LICENSE](LICENSE).
