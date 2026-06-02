# References

The sources this project was built from. Where a primary source is a man page
or kernel document it is linked rather than copied in; the books are cited.

## Processes, pipes, signals, job control

- **W. R. Stevens and S. A. Rago, _Advanced Programming in the UNIX
  Environment_ (3rd ed.)** - Chapters 8 (process control), 9 (process groups,
  sessions, job control), and 10 (signals). The job-control design here
  (process groups per pipeline, `tcsetpgrp` to hand the terminal to the
  foreground job, `SIGTSTP`/`SIGCONT` for suspend/resume) follows this
  treatment.
- **The GNU C Library Manual, "Implementing a Job Control Shell"** -
  https://www.gnu.org/software/libc/manual/html_node/Implementing-a-Shell.html
  The canonical reference for the terminal-ownership bootstrap, foreground/
  background transitions, and stopped-job bookkeeping. The `init_interactive`
  sequence mirrors its "Initializing the Shell" section.
- **`man 2 sigaction`, `man 2 waitpid`, `man 7 signal-safety`** - used for the
  deferred-reaping design: the `SIGCHLD` handler only sets a flag, and the
  actual `waitpid` loop and job-table update run in normal code, since a C++
  container is not async-signal-safe to mutate.
- **S. Brennan, "Write a Shell in C"** -
  https://brennan.io/2015/01/16/write-a-shell-in-c/ A clear starting point for
  the fork/exec/wait REPL skeleton.

## Globbing and line editing

- **`man 7 glob`, `man 3 fnmatch`** - semantics for `*`, `?`, and `[...]`
  classes that the from-scratch matcher in `glob.cpp` reproduces.
- **VT100 / ANSI escape sequences** and **`man 3 termios`** - raw-mode line
  editing (cursor moves, line clear) and arrow-key history navigation.

## Memory allocator

- **B. W. Kernighan and D. M. Ritchie, _The C Programming Language_ (2nd ed.),
  section 8.7** - the storage allocator (free list, first fit, coalescing)
  that `allocator.cpp` is modeled on.
- **D. Lea, "A Memory Allocator" (dlmalloc notes)** -
  https://gee.cs.oswego.edu/dl/html/malloc.html - boundary tags and coalescing
  background.

## Container runtime (namespaces, cgroups, pivot_root)

- **`man 7 namespaces`, `man 2 clone`, `man 2 unshare`** - the namespace flags
  (`CLONE_NEWPID`, `CLONE_NEWNS`, `CLONE_NEWNET`, `CLONE_NEWUTS`,
  `CLONE_NEWIPC`) `crun` passes to `clone()`.
- **The Linux kernel cgroup v2 documentation** -
  https://docs.kernel.org/admin-guide/cgroup-v2.html - `cgroup.subtree_control`,
  `memory.max`, `cpu.max`, and the "no internal processes" rule that explains
  why the limits are written to a child cgroup.
- **`man 2 pivot_root`, `man 2 mount`** - changing the root filesystem and the
  mount-propagation (`MS_PRIVATE`, `MS_BIND`) steps `crun` performs before
  exec.
- **L. Rami, "Containers from scratch"** and the OCI runtime spec - background
  on how production runtimes (runc) compose the same primitives.
