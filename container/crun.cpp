// crun - a from-scratch mini container runtime (Linux only).
//
// It isolates a process the way Docker does at the kernel level, using the
// same primitives: Linux namespaces (PID, mount, network, UTS, IPC) created
// with clone(), a cgroups v2 limit on memory and CPU, and pivot_root into a
// new root filesystem. The point is to show that "a container" is just a
// normal process the kernel has been told to view in isolation.
//
//   crun run [--mem BYTES] [--cpu PERCENT] <rootfs> -- <cmd> [args...]
//
// Build (on Linux):  g++ -std=c++17 -O2 -o crun crun.cpp
// Demo:              see container/demo.sh
//
// This file is intentionally Linux-only. On other platforms it compiles to a
// short message so the repo still builds everywhere.

#if !defined(__linux__)
#include <cstdio>
int main() {
    std::fprintf(stderr,
        "crun: the container runtime targets Linux (namespaces, cgroups v2, "
        "pivot_root).\nRun it inside the Linux VM - see container/README.md.\n");
    return 1;
}
#else

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <sched.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr size_t kStackSize = 1 << 20; // 1 MiB child stack

struct Config {
    std::string rootfs;
    std::vector<char *> cmd;
    long mem_bytes = 0;   // 0 = no memory cap
    long cpu_percent = 0; // 0 = no cpu cap
    int sync_rfd = -1;    // child reads this once cgroup is set up
    int sync_wfd = -1;    // child closes its inherited copy of the write end
};

void die(const char *msg) {
    std::fprintf(stderr, "crun: %s: %s\n", msg, std::strerror(errno));
    _exit(1);
}

bool write_file(const std::string &path, const std::string &value) {
    int fd = open(path.c_str(), O_WRONLY);
    if (fd < 0) return false;
    ssize_t n = write(fd, value.data(), value.size());
    close(fd);
    return n == (ssize_t)value.size();
}

// pivot_root has no glibc wrapper everywhere; call it directly.
int pivot_root(const char *new_root, const char *put_old) {
    return syscall(SYS_pivot_root, new_root, put_old);
}

// Runs inside the new namespaces. Builds the isolated view, then execs.
int child_main(void *arg) {
    Config *cfg = static_cast<Config *>(arg);

    // Close our inherited copy of the write end, otherwise the read below
    // could never see EOF (we would be holding a writer open ourselves).
    close(cfg->sync_wfd);

    // Wait until the parent has placed us in the cgroup, so our very first
    // allocations are already accounted and capped.
    char tok;
    if (read(cfg->sync_rfd, &tok, 1) < 0) { /* parent released us: proceed */ }
    close(cfg->sync_rfd);

    if (sethostname("container", 9) < 0) die("sethostname");

    // Stop mount changes from propagating back to the host mount namespace.
    if (mount(nullptr, "/", nullptr, MS_REC | MS_PRIVATE, nullptr) < 0)
        die("mount / private");

    // pivot_root needs the new root to be a mount point: bind it onto itself.
    if (mount(cfg->rootfs.c_str(), cfg->rootfs.c_str(), nullptr,
              MS_BIND | MS_REC, nullptr) < 0)
        die("bind rootfs");

    // A fresh /proc so the contained process sees only its own PID namespace.
    std::string proc = cfg->rootfs + "/proc";
    mkdir(proc.c_str(), 0555);
    if (mount("proc", proc.c_str(), "proc", 0, nullptr) < 0)
        die("mount /proc");

    // pivot_root: make rootfs the new / and stash the old root under /.oldroot.
    std::string oldroot = cfg->rootfs + "/.oldroot";
    mkdir(oldroot.c_str(), 0700);
    if (pivot_root(cfg->rootfs.c_str(), oldroot.c_str()) < 0)
        die("pivot_root");
    if (chdir("/") < 0) die("chdir /");

    // Detach and remove the old root so the container cannot reach the host fs.
    if (umount2("/.oldroot", MNT_DETACH) < 0) die("umount oldroot");
    rmdir("/.oldroot");

    execvp(cfg->cmd[0], cfg->cmd.data());
    die("execvp"); // only reached on failure
    return 127;
}

// Create a cgroup v2 group for the child and apply the limits.
void setup_cgroup(pid_t child, const Config &cfg) {
    const std::string base = "/sys/fs/cgroup";

    // Enable the controllers we need in the root's subtree. The true root
    // cgroup is exempt from the "no internal processes" rule, so this is
    // allowed even though processes live in the root.
    write_file(base + "/cgroup.subtree_control", "+memory +cpu");

    std::string group = base + "/crun." + std::to_string(getpid());
    if (mkdir(group.c_str(), 0755) < 0 && errno != EEXIST) {
        std::fprintf(stderr, "crun: warning: mkdir cgroup failed: %s\n",
                     std::strerror(errno));
        return;
    }

    if (cfg.mem_bytes > 0) {
        if (!write_file(group + "/memory.max", std::to_string(cfg.mem_bytes)))
            std::fprintf(stderr, "crun: warning: could not set memory.max\n");
        write_file(group + "/memory.swap.max", "0");
    }
    if (cfg.cpu_percent > 0) {
        // cpu.max = "QUOTA PERIOD"; 100000us period scaled by the percentage.
        long quota = cfg.cpu_percent * 1000;
        write_file(group + "/cpu.max", std::to_string(quota) + " 100000");
    }

    // Move the child into the group; from now on its usage is accounted here.
    if (!write_file(group + "/cgroup.procs", std::to_string(child)))
        std::fprintf(stderr, "crun: warning: could not add pid to cgroup\n");
}

void usage() {
    std::fprintf(stderr,
        "usage: crun run [--mem BYTES] [--cpu PERCENT] <rootfs> -- <cmd> [args]\n");
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2 || std::strcmp(argv[1], "run") != 0) { usage(); return 2; }

    Config cfg;
    int i = 2;
    for (; i < argc; ++i) {
        if (std::strcmp(argv[i], "--mem") == 0 && i + 1 < argc) {
            cfg.mem_bytes = std::strtol(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--cpu") == 0 && i + 1 < argc) {
            cfg.cpu_percent = std::strtol(argv[++i], nullptr, 10);
        } else {
            break;
        }
    }
    if (i >= argc) { usage(); return 2; }
    cfg.rootfs = argv[i++];

    if (i >= argc || std::strcmp(argv[i], "--") != 0) { usage(); return 2; }
    ++i; // skip --
    for (; i < argc; ++i) cfg.cmd.push_back(argv[i]);
    if (cfg.cmd.empty()) { usage(); return 2; }
    cfg.cmd.push_back(nullptr);

    // Sync pipe: parent sets up the cgroup, then releases the child.
    int sync_pipe[2];
    if (pipe(sync_pipe) < 0) { perror("crun: pipe"); return 1; }
    cfg.sync_rfd = sync_pipe[0];
    cfg.sync_wfd = sync_pipe[1];

    // The namespaces we create. NEWPID makes the child PID 1 in its tree;
    // NEWNS/NEWUTS/NEWNET/NEWIPC isolate mounts, hostname, network, and IPC.
    int flags = CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWNET |
                CLONE_NEWIPC | SIGCHLD;

    std::vector<char> stack(kStackSize);
    pid_t child = clone(child_main, stack.data() + kStackSize, flags, &cfg);
    if (child < 0) { perror("crun: clone"); return 1; }

    std::printf("crun: started container pid %d (host view)\n", child);
    setup_cgroup(child, cfg);

    // Release the child now that limits are in place: a byte plus closing the
    // write end both wake the child's read().
    if (write(sync_pipe[1], "go", 1) < 0) { /* child may have exited */ }
    close(sync_pipe[1]);
    close(sync_pipe[0]);

    int status = 0;
    if (waitpid(child, &status, 0) < 0) { perror("crun: waitpid"); return 1; }

    if (WIFEXITED(status)) {
        int code = WEXITSTATUS(status);
        std::printf("crun: container exited with code %d\n", code);
        return code;
    }
    if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        std::printf("crun: container killed by signal %d (%s)\n", sig,
                    strsignal(sig));
        return 128 + sig;
    }
    return 0;
}

#endif // __linux__
