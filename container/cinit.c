/* cinit - a tiny statically-linked program used as the workload inside crun.
 *
 * Built with `gcc -static`, it needs no shared libraries, so a container
 * rootfs containing only this one file is enough to demonstrate isolation.
 *
 *   cinit            print identity: pid, hostname, visible processes, uid
 *   cinit hog <MB>   allocate and touch <MB> MiB to test the cgroup memory cap
 *
 * Inside crun the process should report pid 1 (its own PID namespace),
 * hostname "container" (its own UTS namespace), and only a couple of visible
 * processes (its own PID namespace + freshly mounted /proc).
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int count_processes(void) {
    DIR *d = opendir("/proc");
    if (!d) return -1;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        /* A numeric name under /proc is a process. */
        if (e->d_name[0] >= '1' && e->d_name[0] <= '9') ++n;
    }
    closedir(d);
    return n;
}

static int hog(int mib) {
    const size_t chunk = 1024 * 1024;
    printf("cinit: allocating %d MiB and touching every page...\n", mib);
    fflush(stdout);
    for (int i = 0; i < mib; ++i) {
        char *p = (char *)malloc(chunk);
        if (!p) {
            printf("cinit: malloc failed at %d MiB\n", i);
            return 1;
        }
        memset(p, 1, chunk); /* fault the pages in so they count against the cap */
        if ((i + 1) % 16 == 0) {
            printf("cinit: touched %d MiB\n", i + 1);
            fflush(stdout);
        }
    }
    printf("cinit: reached %d MiB without being killed\n", mib);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "hog") == 0) {
        return hog(atoi(argv[2]));
    }

    char host[256] = {0};
    gethostname(host, sizeof(host) - 1);
    printf("cinit: pid=%d  hostname=%s  uid=%d  visible_processes=%d\n",
           (int)getpid(), host, (int)getuid(), count_processes());
    return 0;
}
