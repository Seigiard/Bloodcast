// Graphics drivers turn our programs into their own, and keep those. Where there are none yet, after installing or with a
// new driver, that takes up to a second, and it would be the first opening that waits. So soon after login a process beside
// Bloodcast draws one of everything where nobody sees it, and ends: nothing of it stays in memory.
#include "host.h"
#include "gpu.h"
#include "window.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static pid_t preparing;
static int until;

static void prepared(void *unused) {
    (void)unused;
    bloodcast_unwatch(until);
    close(until);
    while (waitpid(preparing, NULL, 0) < 0 && errno == EINTR) {}
}

static void prepare(void *unused) {
    (void)unused;
    int ends[2];
    // Whoever has opened it by now has waited already.
    if (*bloodcast_windows() || pipe2(ends, O_CLOEXEC)) return;
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    // It says nothing there. That end closes when the process ends.
    posix_spawn_file_actions_adddup2(&files, ends[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    char *argv[] = { "bloodcast", "--prepare", NULL };
    bool ok = posix_spawn(&preparing, "/proc/self/exe", &files, NULL, argv, environ) == 0;
    posix_spawn_file_actions_destroy(&files);
    close(ends[1]);
    until = ends[0];
    if (ok) bloodcast_watch(until, prepared, NULL);
    else close(until);
}

void bloodcast_prepare_soon(void) { bloodcast_after(3000, prepare, NULL); }

// Whether this process was started for that, and is done.
bool bloodcast_prepared(void) {
    if (!bloodcast_started_as("--prepare")) return false;
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    alarm(30);
    nice(19);
    bool wayland = bloodcast_wl_places();
    // What Mesa makes of a program it kept differs a little from what it made of ours, and is kept as well. After four
    // rounds nothing new comes.
    for (int i = 0; i < 4; i++) bloodcast_gpu_prepare(wayland ? BLOODCAST_GPU_WAYLAND : BLOODCAST_GPU_X11, wayland ? bloodcast_wl() : NULL);
    return true;
}
