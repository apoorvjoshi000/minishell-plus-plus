# Performance and correctness report

All numbers below are measured, with the command to reproduce each. The shell
itself is POSIX and was measured natively on macOS; the Linux-only container
runtime was measured inside an ARM64 Linux environment.

## Machine

- **Shell:** Apple M1 (8 GB), macOS (Darwin 25.2, arm64), Apple clang 21.
- **Container runtime (`crun`):** ARM64 Linux, cgroup v2 unified hierarchy,
  GCC 14, run privileged with the host cgroup namespace (Colima VM on the same
  M1). Linux is required because namespaces, cgroups, and `pivot_root` are
  Linux kernel features.

## Correctness

| Suite | Result | Reproduce |
|-------|--------|-----------|
| Unit tests (tokenizer, parser, glob, expansion, allocator, history, fork guard) | 77 checks, 0 failures | `make check` |
| Behavior vs bash (echo, pipes 2-4 deep, redirection, globbing, quoting, `;`, `&&`/`\|\|`, `$VAR`) | 29 / 29 match bash stdout | `make test` |
| Job control over a real pty (Ctrl-Z, bg, fg, Ctrl-C survival) | 3 / 3 pass | `make test-jobctl` |

The behavior harness runs each command line through both MiniShell++ (`-c`) and
`bash` and diffs stdout, so "behaves like bash" is checked, not asserted.

## Throughput

Measured by feeding N commands into one shell session (so the cost is the
shell's own fork/exec/pipe/wait, not repeated process startup):

| Workload | Latency |
|----------|---------|
| 4-stage pipeline (`printf ... \| cat \| cat \| wc -l`), 2000 iterations | **0.141 ms** per pipeline |
| Single external command (`true`), 4000 iterations | **0.068 ms** per launch |

This is fork + exec + (pipe + dup2 per stage) + waitpid latency on the M1.

## No zombies

200 background jobs (`true &`) launched back to back, then a final command:

- **0 zombie (defunct) processes** remain.

The SIGCHLD-flagged reaper runs `waitpid(-1, WNOHANG | WUNTRACED | WCONTINUED)`
in a loop at each prompt and inside `wait_for_job`, so finished background
children are always reaped.

## Fork-bomb guard

Sliding window of 40 launches per 2 seconds (default). Feeding 60 rapid
pipeline launches:

- **20 of 60 launches refused** once the rate crossed the threshold; the shell
  stayed responsive instead of wedging.

The window logic is also unit-tested with an injected clock.

## Free-list allocator

Scenario: allocate 200 x 1 KiB blocks, free every other one (maximal
fragmentation), then free the rest.

| State | Free blocks | Largest free block |
|-------|-------------|--------------------|
| Fragmented (100 holes) | 101 | 837 KiB |
| After coalescing | **1** | 1024 KiB |

Boundary-tag coalescing collapsed **101 free blocks to 1 (99% fewer)** and
restored the arena to a single contiguous free region. The `meminfo` builtin
reports the same statistics live for the shell's command journal.

## Container runtime (crun)

Measured with `bash container/demo.sh` in the Linux environment.

**Isolation** - `crun run rootfs -- /cinit`:

```
host sees 4 processes; host hostname is 0d420d50de15
cinit: pid=1  hostname=container  uid=0  visible_processes=1
crun: container exited with code 0
```

The contained process is **PID 1** in its own PID namespace, has its own
hostname **`container`** (UTS namespace), and sees **only itself** through a
freshly mounted `/proc` after `pivot_root` - isolation demonstrated, not
claimed.

**Memory cap** - 256 MiB allocator under a 32 MiB `memory.max`:

```
cinit: allocating 256 MiB and touching every page...
cinit: touched 16 MiB
crun: container killed by signal 9 (Killed)
```

The kernel **OOM-killed** the process with SIGKILL as it crossed the cap,
rather than letting it allocate freely. The same workload at 16 MiB under a
64 MiB cap finishes normally (exit 0).

## Honest caveats

- Throughput is single-machine, single-run wall-clock on an idle laptop; treat
  it as an order-of-magnitude, not a benchmark suite.
- The allocator is a teaching free-list (first-fit + coalescing), not tuned for
  speed or multithreading; it is a standalone object, not a global `malloc`
  override.
- `crun` needs `CAP_SYS_ADMIN` and a writable cgroup v2 tree; cgroup writes are
  best-effort and warn if the environment does not allow them. It is not a
  hardened sandbox (no seccomp, no user-namespace UID mapping).
