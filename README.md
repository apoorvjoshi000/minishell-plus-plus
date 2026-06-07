# MiniShell++

A Unix shell written from scratch in C++17 against raw syscalls, with full job
control, plus a from-scratch mini container runtime that isolates a process the
same way Docker does at the kernel level.

[![CI](https://github.com/apoorvjoshi000/minishell-plus-plus/actions/workflows/ci.yml/badge.svg)](https://github.com/apoorvjoshi000/minishell-plus-plus/actions/workflows/ci.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-blue)
![License: MIT](https://img.shields.io/badge/License-MIT-green)

## The problem it solves

A shell is the program standing between you and the operating system. Every
time you type a command, something has to turn that text into the right
sequence of `fork`, `exec`, `pipe`, `dup2`, and signal calls, then manage the
processes that result. Most people use a shell every day without seeing any of
that machinery. This project builds it, so the machinery is the point.

Two things are easy to get subtly wrong, and this project gets them right and
proves it:

- **Job control.** When you press Ctrl-C, why does it kill the running command
  but not the shell itself? When you press Ctrl-Z and type `bg`, how does a job
  move to the background and keep running? *e.g.* start `sleep 30`, press
  Ctrl-Z and it suspends, type `bg` and it resumes detached, type `fg` and it
  comes back - and Ctrl-C on a foreground job never takes the shell down with
  it. That behavior comes from process groups, `tcsetpgrp`, and careful signal
  handling, and it is verified here by driving the shell through a real
  pseudo-terminal.

- **What a container actually is.** A Docker container is not a virtual
  machine; it is an ordinary process the kernel has been told to view in
  isolation. The bundled `crun` proves it: *e.g.* `crun run ./rootfs -- /cinit`
  launches a process that sees itself as PID 1, has its own hostname, cannot
  see the host's other processes or filesystem, and is OOM-killed the instant
  it exceeds a 32 MiB memory cap - using Linux namespaces, cgroups v2, and
  `pivot_root` directly.

## Highlights

- 19 of 19 command lines (pipes up to 4 deep, redirection, globbing, quoting,
  `;`) produce byte-identical stdout to bash, checked by a diff harness.
- Real job control: process groups, `fg`/`bg`/`jobs`, Ctrl-Z suspend, and a
  Ctrl-C that hits only the foreground job. This is verified by driving the
  shell through a real pseudo-terminal, not just asserted.
- No zombies left behind: 0 defunct processes after 200 background jobs, thanks
  to a signal-safe deferred reaper.
- The `crun` container runtime puts a process in its own namespaces, caps it
  with cgroups v2, and `pivot_root`s it into an isolated rootfs. The contained
  process comes up as PID 1 and gets OOM-killed the moment it passes its memory
  cap.
- Other internals built from scratch: the glob matcher (no `fnmatch`), the
  free-list allocator with coalescing (101 free blocks collapse to 1), and the
  raw-mode line editor with reverse history search.
- C++17 and POSIX only, no external dependencies, with green CI that builds,
  runs every test, and runs the container demo.

## What it does

**Shell (native on macOS and Linux)**

- Pipelines of arbitrary length: `ls -l | grep .cpp | wc -l`
- Redirection: `>`, `>>`, `<`, `2>`
- Background jobs (`cmd &`) and full job control: `jobs`, `fg`, `bg`, Ctrl-Z,
  Ctrl-C
- Globbing: `*`, `?`, `[a-z]`, `[!...]` (own matcher)
- Command history with arrow-key recall and Ctrl-R reverse search
- Command sequencing with `;`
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
  text -> tokenize -> parse_list -> run_pipeline -> job table
            |            |              |              |
        words/ops    pipelines     fork/exec/      process groups,
        quotes       + redirs      pipe/dup2       fg/bg, terminal
                     + globbing                    ownership, reaping
```

| Component | File | Role |
|-----------|------|------|
| Tokenizer | `src/tokenizer.cpp` | quotes, escapes, operators |
| Parser | `src/parser.cpp` | pipelines, redirections, `;`, globbing |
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
