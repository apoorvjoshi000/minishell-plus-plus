# crun - a mini container runtime

`crun` is the systems-deep part of this project. It isolates a process using
the same kernel primitives Docker uses, written from scratch in about 250
lines of C++:

- **Linux namespaces** via `clone()` with `CLONE_NEWPID | CLONE_NEWNS |
  CLONE_NEWNET | CLONE_NEWUTS | CLONE_NEWIPC` - so the contained process gets
  its own PID tree (it sees itself as PID 1), its own mount table, network
  stack, hostname, and IPC.
- **cgroups v2** to cap memory and CPU: `crun` creates a cgroup under
  `/sys/fs/cgroup`, writes `memory.max` / `cpu.max`, and moves the child into
  it before it runs, so the limit is enforced from the first allocation.
- **`pivot_root`** onto a bind-mounted rootfs (plus a fresh `/proc`) so the
  container cannot see the host filesystem.

## Why it is separate from the shell

The base shell (`../`) is POSIX and runs natively on macOS. Namespaces,
cgroups v2, and `pivot_root` are Linux-only kernel features, so `crun` targets
Linux and is built and demonstrated inside a Linux environment. On macOS the
binary compiles to a one-line message pointing here.

## Running the demo

On a Linux host with cgroup v2, as root:

```bash
./demo.sh
```

On macOS (Apple Silicon) with Docker / Colima, the wrapper runs the demo in a
privileged Linux container that shares the host cgroup namespace:

```bash
./run_in_docker.sh
```

The demo does three things:

1. **Isolation** - runs `cinit`, which reports `pid=1`, `hostname=container`,
   and only a couple of visible processes, proving the PID/UTS/mount namespaces
   took effect.
2. **Memory cap** - runs a 256 MiB allocator under a 32 MiB `memory.max`; the
   kernel OOM-kills it near the cap (the process is killed by SIGKILL, not
   given the memory), which `crun` reports.
3. **Under the cap** - the same workload at 16 MiB under a 64 MiB cap finishes
   normally.

## Files

| File | Purpose |
|------|---------|
| `crun.cpp` | the runtime: namespaces + cgroups + pivot_root |
| `cinit.c` | a static workload that prints its identity or hogs memory |
| `demo.sh` | build, assemble a one-file rootfs, run the three demos |
| `run_in_docker.sh` | run the demo in a privileged Linux container from macOS |

## Caveats

- Requires `CAP_SYS_ADMIN` (root, or `--privileged` in Docker) - creating
  namespaces and writing cgroup files is privileged.
- cgroup writes are best-effort: if the environment does not expose a writable
  cgroup v2 tree, `crun` prints a warning and still demonstrates the
  namespaces.
- This is a teaching runtime, not a hardened sandbox: no seccomp, no user
  namespace UID mapping, no capability dropping.
