#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static pid_t bc_spawn_plugin(NSArray<NSString *> *args, NSString *cwd, NSString *dataDir,
                             int input, int output) {
    // User programs must not inherit Bloodcast's privacy permissions.
    int (*disclaim)(posix_spawnattr_t *, int) = dlsym(RTLD_DEFAULT, "responsibility_spawnattrs_setdisclaim");
    if (!disclaim || !args.count || args.count > 16) return 0;
    char *program[17] = {0};
    for (NSUInteger i = 0; i < args.count; i++) program[i] = (char *)args[i].UTF8String;
    NSString *executable = args.firstObject;
    if (!executable.isAbsolutePath) executable = [cwd stringByAppendingPathComponent:executable];
    NSString *home = [@"HOME=" stringByAppendingString:NSHomeDirectory()];
    NSString *data = [@"BLOODCAST_PLUGIN_DATA=" stringByAppendingString:dataDir];
    char *env[] = {"PATH=/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin:/usr/local/bin",
                   "LC_ALL=en_US.UTF-8", (char *)home.UTF8String, (char *)data.UTF8String, NULL};
    posix_spawnattr_t attr;
    posix_spawn_file_actions_t files;
    if (posix_spawnattr_init(&attr)) return 0;
    if (posix_spawn_file_actions_init(&files)) {
        posix_spawnattr_destroy(&attr);
        return 0;
    }
    sigset_t none, usual;
    sigemptyset(&none);
    sigfillset(&usual);
    sigdelset(&usual, SIGKILL);
    sigdelset(&usual, SIGSTOP);
    short flags = POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    pid_t pid = 0;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    // The replacement for addchdir_np requires macOS 26.
    int bad = posix_spawn_file_actions_addchdir_np(&files, cwd.fileSystemRepresentation);
#pragma clang diagnostic pop
    if (!bad) bad = posix_spawnattr_setflags(&attr, flags);
    if (!bad) bad = posix_spawnattr_setsigmask(&attr, &none);
    if (!bad) bad = posix_spawnattr_setsigdefault(&attr, &usual);
    if (!bad) bad = disclaim(&attr, 1);
    if (!bad) bad = posix_spawn_file_actions_adddup2(&files, input, STDIN_FILENO);
    if (!bad) bad = posix_spawn_file_actions_adddup2(&files, output, STDOUT_FILENO);
    if (!bad) bad = posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    if (!bad) bad = posix_spawn(&pid, executable.fileSystemRepresentation, &files, &attr, program, env);
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&attr);
    return bad ? 0 : pid;
}

static void bc_close_plugin_fd(int *fd) {
    if (*fd >= 0) close(*fd);
    *fd = -1;
}

static NSString *bc_exchange_plugin(pid_t *pid, int *writer, int reader, NSData *input,
                                    NSMutableData *output, uint64_t deadline, BOOL (^cancelled)(void)) {
    size_t sent = 0;
    BOOL eof = NO;
    for (;;) {
        if (cancelled && cancelled()) return @"Plugin cancelled";
        if (clock_gettime_nsec_np(CLOCK_MONOTONIC) >= deadline) return @"Plugin timed out";
        if (eof && *writer < 0) {
            int status;
            pid_t done = waitpid(*pid, &status, WNOHANG);
            if (done > 0 || (done < 0 && errno != EINTR)) {
                *pid = 0;
                if (done < 0 || !WIFEXITED(status)) return @"Plugin failed";
                int code = WEXITSTATUS(status);
                return code ? [NSString stringWithFormat:@"Plugin exited with code %d",code] : nil;
            }
            usleep(10000);
            continue;
        }
        struct pollfd fds[] = {{*writer, POLLOUT, 0}, {eof ? -1 : reader, POLLIN, 0}};
        if (poll(fds, 2, 25) < 0) {
            if (errno == EINTR) continue;
            return @"Plugin I/O failed";
        }
        if (fds[0].revents) {
            ssize_t n = write(*writer, (const char *)input.bytes + sent, input.length - sent);
            if (n < 0 && errno != EINTR && errno != EAGAIN) return @"Plugin input failed";
            if (n > 0) sent += n;
            if (sent == input.length) bc_close_plugin_fd(writer);
        }
        if (fds[1].revents) {
            char buffer[8192];
            ssize_t n = read(reader, buffer, sizeof(buffer));
            if (n < 0 && errno != EINTR && errno != EAGAIN) return @"Plugin output failed";
            if (n == 0) eof = YES;
            if (n > 0) {
                if (output.length + n > 65536) return @"Plugin response too large";
                [output appendBytes:buffer length:n];
            }
        }
    }
}

typedef NS_ENUM(int, BCPluginOperation) {
    BCDecorate,
    BCInvoke,
    BCTransform,
    BCQuery
};

static NSString *bc_execute_plugin(NSArray<NSString *> *args, NSString *cwd, NSString *dataDir,
                                   NSData *input, NSMutableData *output, BCPluginOperation operation,
                                   BOOL (^cancelled)(void)) {
    if (input.length > 16384) return @"Plugin request too large";
    if (![NSFileManager.defaultManager createDirectoryAtPath:dataDir withIntermediateDirectories:YES
                                                attributes:@{NSFilePosixPermissions: @0700} error:nil])
        return @"Plugin data folder unavailable";
    int in[2] = {-1, -1}, out[2] = {-1, -1};
    NSString *error = @"Plugin could not start";
    if (pipe(in) == 0 && pipe(out) == 0 && fcntl(in[1], F_SETNOSIGPIPE, 1) == 0 &&
        fcntl(in[1], F_SETFL, O_NONBLOCK) == 0 && fcntl(out[0], F_SETFL, O_NONBLOCK) == 0) {
        uint64_t deadline = clock_gettime_nsec_np(CLOCK_MONOTONIC) + (operation == BCTransform ? 45 : operation == BCInvoke ? 10 : operation == BCQuery ? 2 : 3) * NSEC_PER_SEC;
        pid_t pid = 0;
        if (cancelled && cancelled()) error = @"Plugin cancelled";
        else pid = bc_spawn_plugin(args, cwd, dataDir, in[0], out[1]);
        bc_close_plugin_fd(&in[0]);
        bc_close_plugin_fd(&out[1]);
        if (pid) {
            error = bc_exchange_plugin(&pid, &in[1], out[0], input, output, deadline, cancelled);
            bc_close_plugin_fd(&in[1]);
            // Hold the leader's PID until the group is gone, even if a descendant alone holds stdout.
            if (pid) {
                kill(-pid, SIGTERM);
                usleep(250000);
                kill(-pid, SIGKILL);
                while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
            }
        }
    }
    bc_close_plugin_fd(&in[0]);
    bc_close_plugin_fd(&in[1]);
    bc_close_plugin_fd(&out[0]);
    bc_close_plugin_fd(&out[1]);
    return error;
}

static void bc_run_plugin(NSArray<NSString *> *args, NSString *cwd, NSString *dataDir, NSData *input,
                          BCPluginOperation operation, BOOL (^cancelled)(void), void (^finish)(NSData *, NSString *)) {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            NSMutableData *output = [NSMutableData data];
            NSString *error = bc_execute_plugin(args, cwd, dataDir, input, output, operation, cancelled);
            dispatch_async(dispatch_get_main_queue(), ^{ finish(error ? nil : output, error); });
        }
    });
}
