// What the search tells about this computer, see machine.blood.
#include "host.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

// The first line of a file in /sys or /etc into `out`.
static bool line_of(char *out, size_t cap, const char *folder, const char *name) {
    char path[600];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    FILE *f = fopen(path, "re");
    if (!f) return false;
    bool got = fgets(out, (int)cap, f);
    fclose(f);
    if (got) out[strcspn(out, "\n")] = 0;
    return got;
}

static double number_of(const char *folder, const char *name) {
    char text[64];
    return line_of(text, sizeof text, folder, name) ? strtod(text, NULL) : 0;
}

// The value of `key` in lines of KEY=value or KEY="value", or an empty string.
static void value_of(char *out, size_t cap, const char *path, const char *key) {
    char line[600];
    *out = 0;
    FILE *f = fopen(path, "re");
    if (!f) return;
    while (!*out && fgets(line, sizeof line, f)) {
        size_t n = strlen(key);
        if (strncmp(line, key, n) || line[n] != '=') continue;
        char *from = line + n + 1;
        from += strspn(from, "\"'");
        from[strcspn(from, "\"'\n")] = 0;
        snprintf(out, cap, "%s", from);
    }
    fclose(f);
}

// The address that this computer talks to other networks with. Connecting a datagram socket sends nothing: it only
// chooses the way.
static bool own_address(int family, char *out, size_t cap) {
    union { struct sockaddr any; struct sockaddr_in four; struct sockaddr_in6 six; } to = {};
    socklen_t size = family == AF_INET ? sizeof to.four : sizeof to.six;
    to.any.sa_family = (sa_family_t)family;
    // Addresses that are set aside for examples.
    if (family == AF_INET) to.four.sin_port = htons(9), inet_pton(AF_INET, "192.0.2.1", &to.four.sin_addr);
    else to.six.sin6_port = htons(9), inet_pton(AF_INET6, "2001:db8::1", &to.six.sin6_addr);
    int s = socket(family, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (s < 0) return false;
    bool there = !connect(s, &to.any, size) && !getsockname(s, &to.any, &size);
    close(s);
    return there && inet_ntop(family, family == AF_INET ? (void *)&to.four.sin_addr : (void *)&to.six.sin6_addr, out, (socklen_t)cap);
}

static void address(char *out, size_t cap) {
    char own[INET6_ADDRSTRLEN], each[INET6_ADDRSTRLEN], path[200];
    *out = 0;
    if (!own_address(AF_INET, own, sizeof own) && !own_address(AF_INET6, own, sizeof own)) return;
    const char *kind = "";
    struct ifaddrs *all = NULL;
    if (getifaddrs(&all)) all = NULL;
    for (struct ifaddrs *a = all; a; a = a->ifa_next) {
        int family = a->ifa_addr ? a->ifa_addr->sa_family : 0;
        if (family != AF_INET && family != AF_INET6) continue;
        void *bytes = family == AF_INET ? (void *)&((struct sockaddr_in *)a->ifa_addr)->sin_addr : (void *)&((struct sockaddr_in6 *)a->ifa_addr)->sin6_addr;
        if (!inet_ntop(family, bytes, each, sizeof each) || strcmp(each, own)) continue;
        snprintf(path, sizeof path, "/sys/class/net/%s/phy80211", a->ifa_name);
        if (!access(path, F_OK)) kind = "Wi-Fi";
        else if (!strncmp(a->ifa_name, "en", 2) || !strncmp(a->ifa_name, "eth", 3)) kind = "Ethernet";
        else if (!strncmp(a->ifa_name, "tun", 3) || !strncmp(a->ifa_name, "wg", 2) || !strncmp(a->ifa_name, "tailscale", 9) || !strncmp(a->ifa_name, "ppp", 3)) kind = "VPN";
    }
    freeifaddrs(all);
    snprintf(out, cap, "%s\t%s", own, kind);
}

// All batteries of the computer as one. Those of mice and headphones say that they belong to a device.
static void battery(char *out, size_t cap) {
    static const char *const base = "/sys/class/power_supply";
    double now = 0, full = 0, flow = 0, parts = 0;
    int count = 0;
    bool charging = false, draining = false, done = true;
    DIR *all = opendir(base);
    *out = 0;
    for (struct dirent *e; all && (e = readdir(all));) {
        char folder[400], text[64];
        snprintf(folder, sizeof folder, "%s/%s", base, e->d_name);
        if (e->d_name[0] == '.' || !line_of(text, sizeof text, folder, "type") || strcmp(text, "Battery")) continue;
        if (line_of(text, sizeof text, folder, "scope") && !strcmp(text, "Device")) continue;
        bool energy = number_of(folder, "energy_full") > 0;
        now += number_of(folder, energy ? "energy_now" : "charge_now");
        full += number_of(folder, energy ? "energy_full" : "charge_full");
        double each = number_of(folder, energy ? "power_now" : "current_now");
        flow += each < 0 ? -each : each;
        parts += number_of(folder, "capacity");
        count++;
        if (!line_of(text, sizeof text, folder, "status")) *text = 0;
        charging |= !strcmp(text, "Charging");
        draining |= !strcmp(text, "Discharging");
        done &= !strcmp(text, "Full");
    }
    if (all) closedir(all);
    if (!count) return;
    double percent = full > 0 ? now / full * 100 : parts / count, left = charging ? full - now : now;
    int minutes = flow > 0 && full > 0 && (charging || draining) ? (int)(left / flow * 60) : -1;
    snprintf(out, cap, "%d\t%s\t%d", percent > 100 ? 100 : (int)(percent + 0.5), charging ? "charging" : draining ? "battery" : done ? "full" : "mains", minutes);
}

static void storage(char *out, size_t cap) {
    const char *home = getenv("HOME");
    struct statvfs v;
    *out = 0;
    if (!statvfs(home && *home ? home : "/", &v)) snprintf(out, cap, "%llu\t%llu", (unsigned long long)v.f_bavail * v.f_frsize, (unsigned long long)v.f_blocks * v.f_frsize);
}

static void memory(char *out, size_t cap) {
    unsigned long long all = 0, open = 0, n;
    char line[200];
    FILE *f = fopen("/proc/meminfo", "re");
    while (f && fgets(line, sizeof line, f)) {
        if (sscanf(line, "MemTotal: %llu", &n) == 1) all = n * 1024;
        if (sscanf(line, "MemAvailable: %llu", &n) == 1) open = n * 1024;
    }
    if (f) fclose(f);
    snprintf(out, cap, "%llu\t%llu", all - open, all);
}

// The first name that the desktop goes by. Some systems put their own before GNOME's, like ubuntu:GNOME, but
// Budgie:GNOME is Budgie.
static void desktop(char *out, size_t cap) {
    const char *now = getenv("XDG_CURRENT_DESKTOP") ?: "";
    if (islower(*now) && strstr(now, ":GNOME")) now = "GNOME";
    if (!strncmp(now, "X-", 2)) now += 2;
    snprintf(out, cap, "%.*s", (int)strcspn(now, ":"), now);
}

// Writes fact number `which`, in parts that are apart by tabs, and returns the length.
uint64_t bloodcast_machine(uint64_t which, uint8_t *out, size_t cap) {
    char text[1000] = "", name[300], host[300] = "";
    struct timespec on = {};
    switch (which) {
        case 0: address(text, sizeof text); break;
        case 1: battery(text, sizeof text); break;
        case 2: storage(text, sizeof text); break;
        case 3: memory(text, sizeof text); break;
        case 4:
            clock_gettime(CLOCK_BOOTTIME, &on);
            snprintf(text, sizeof text, "%lld", (long long)on.tv_sec);
            break;
        case 5:
            value_of(name, sizeof name, "/etc/os-release", "PRETTY_NAME");
            desktop(host, sizeof host);
            // The session says tty when the desktop was started by hand.
            snprintf(text, sizeof text, "%s\t%s%s%s", *name ? name : "Linux", host, *host ? " on " : "", getenv("WAYLAND_DISPLAY") ? "Wayland" : "X11");
            break;
        default:
            gethostname(host, sizeof host - 1);
            value_of(name, sizeof name, "/etc/machine-info", "PRETTY_HOSTNAME");
            snprintf(text, sizeof text, "%s\t%s", *name ? name : host, *name ? host : "");
    }
    return bloodcast_put_text(text, out, cap);
}
