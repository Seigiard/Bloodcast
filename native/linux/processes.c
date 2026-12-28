// The user's own processes, from /proc.
#include "window.h"
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

// The file a process runs, or false for one of another user's or of the kernel.
static bool file_of(int64_t pid, char *path, size_t cap) {
    char link[64];
    snprintf(link, sizeof link, "/proc/%lld/exe", (long long)pid);
    ssize_t n = readlink(link, path, cap - 1);
    if (n <= 0) return false;
    path[n] = 0;
    // An update has replaced it since.
    static const char gone[] = " (deleted)";
    size_t end = sizeof gone - 1;
    if ((size_t)n > end && !strcmp(path + n - end, gone)) path[(size_t)n - end] = 0;
    return !strpbrk(path, "\t\n");
}

static FILE *open_fact(const char *pid, const char *what) {
    char path[300];
    snprintf(path, sizeof path, "/proc/%s/%s", pid, what);
    return fopen(path, "re");
}

// --- Ports

typedef struct { unsigned long long inode; unsigned port; } Door;
typedef struct { Door *all; size_t n; } Doors;

// Adds the sockets of `file` that wait for others and are the user's own.
static void find_doors(Doors *doors, const char *file) {
    FILE *f = fopen(file, "re");
    char line[512];
    // The first line names the columns. A state of 0A is one that listens.
    if (f && fgets(line, sizeof line, f)) while (fgets(line, sizeof line, f)) {
        unsigned port, state, uid;
        unsigned long long inode;
        if (sscanf(line, " %*d: %*[0-9A-Fa-f]:%x %*[0-9A-Fa-f]:%*x %x %*x:%*x %*x:%*x %*x %u %*u %llu", &port, &state, &uid, &inode) != 4 || state != 10 || uid != getuid()) continue;
        doors->all = realloc(doors->all, (doors->n + 1) * sizeof *doors->all);
        if (!doors->all) abort();
        doors->all[doors->n++] = (Door){ inode, port };
    }
    if (f) fclose(f);
}

// Adds a tab and the ports that process `pid` holds, with commas in between, to `out`, or nothing.
static void add_ports_of(Text *out, const char *pid, const Doors *doors) {
    char path[300], link[64];
    snprintf(path, sizeof path, "/proc/%s/fd", pid);
    DIR *fds = doors->n ? opendir(path) : NULL;
    if (!fds) return;
    const char *before = "\t";
    for (struct dirent *d; (d = readdir(fds));) {
        unsigned long long inode;
        ssize_t n = readlinkat(dirfd(fds), d->d_name, link, sizeof link - 1);
        if (n <= 0) continue;
        link[n] = 0;
        if (sscanf(link, "socket:[%llu]", &inode) != 1) continue;
        for (size_t i = 0; i < doors->n; i++) {
            if (doors->all[i].inode != inode) continue;
            char *port = bloodcast_format("%s%u", before, doors->all[i].port);
            bloodcast_add(out, port);
            free(port);
            before = ",";
        }
    }
    closedir(fds);
}

// Writes them one per line: its number, its parent's, nanoseconds on a processor, bytes of memory that it does not share,
// the file it runs, and the ports where it waits for others, if any. Bloodcast itself is left out, with what helps it.
uint64_t bloodcast_processes(uint8_t *out, size_t cap) {
    Text all = {};
    char own[4096];
    if (!file_of(getpid(), own, sizeof own)) own[0] = 0;
    DIR *proc = opendir("/proc");
    if (!proc) return 0;
    Doors doors = {};
    find_doors(&doors, "/proc/self/net/tcp");
    find_doors(&doors, "/proc/self/net/tcp6");
    uint64_t tick = 1000000000ull / (uint64_t)sysconf(_SC_CLK_TCK), page = (uint64_t)sysconf(_SC_PAGESIZE);
    for (struct dirent *d; (d = readdir(proc));) {
        long long pid = strtoll(d->d_name, NULL, 10);
        struct stat st;
        char path[4096], line[1024];
        if (pid <= 1 || pid == getpid() || fstatat(dirfd(proc), d->d_name, &st, 0) || st.st_uid != getuid() || !file_of(pid, path, sizeof path) || !strcmp(path, own)) continue;
        FILE *stat = open_fact(d->d_name, "stat"), *statm = open_fact(d->d_name, "statm");
        long long parent = 0;
        unsigned long long user = 0, system = 0, there = 0, shared = 0;
        // The name comes in parentheses, and can hold some itself.
        char *rest = stat && fgets(line, sizeof line, stat) ? strrchr(line, ')') : NULL;
        bool ok = rest && sscanf(rest + 1, " %*c %lld %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &parent, &user, &system) == 3
            && statm && fscanf(statm, "%*u %llu %llu", &there, &shared) == 2;
        if (stat) fclose(stat);
        if (statm) fclose(statm);
        if (!ok) continue;
        char *row = bloodcast_format("%lld\t%lld\t%llu\t%llu\t%s", pid, parent, (user + system) * tick, (there > shared ? there - shared : 0) * page, path);
        bloodcast_add(&all, row);
        free(row);
        add_ports_of(&all, d->d_name, &doors);
        bloodcast_add(&all, "\n");
    }
    closedir(proc);
    free(doors.all);
    uint64_t n = bloodcast_put_text(all.data ?: "", out, cap);
    free(all.data);
    return n;
}

// Ends a process, with `force` at once, if it still runs the file it was listed with. Returns 1, or 0 when it is gone
// already, or 2 when that is not allowed, or 3 when its windows were asked to close.
uint64_t bloodcast_stop_process(int64_t pid, uint64_t force, const uint8_t *path, size_t len) {
    char now[4096];
    if (pid <= 1 || !file_of(pid, now, sizeof now) || strlen(now) != len || memcmp(now, path, len)) return 0;
    if (!force && bloodcast_close_windows_of(pid)) return 3;
    return kill((pid_t)pid, force ? SIGKILL : SIGTERM) == 0 ? 1 : errno == ESRCH ? 0 : 2;
}
