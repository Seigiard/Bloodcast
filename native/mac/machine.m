// What the search tells about this Mac, see machine.blood.
#import "shared.h"
#import <IOKit/ps/IOPSKeys.h>
#import <IOKit/ps/IOPowerSources.h>
#import <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <mach/mach.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

// The address that this Mac talks to other networks with, or nil. Connecting a datagram socket sends nothing: it only
// chooses the way.
static NSString *own_address(int family) {
    union { struct sockaddr any; struct sockaddr_in four; struct sockaddr_in6 six; } to;
    memset(&to, 0, sizeof to);
    socklen_t size = family == AF_INET ? sizeof to.four : sizeof to.six;
    to.any.sa_len = (uint8_t)size;
    to.any.sa_family = (sa_family_t)family;
    // Addresses that are set aside for examples.
    if (family == AF_INET) {
        to.four.sin_port = htons(9);
        inet_pton(AF_INET, "192.0.2.1", &to.four.sin_addr);
    } else {
        to.six.sin6_port = htons(9);
        inet_pton(AF_INET6, "2001:db8::1", &to.six.sin6_addr);
    }
    int s = socket(family, SOCK_DGRAM, 0);
    if (s < 0) return nil;
    bool there = connect(s, &to.any, size) == 0 && getsockname(s, &to.any, &size) == 0;
    close(s);
    char text[INET6_ADDRSTRLEN];
    if (!there || !inet_ntop(family, family == AF_INET ? (void *)&to.four.sin_addr : (void *)&to.six.sin6_addr, text, sizeof text)) return nil;
    return @(text);
}

// What the interface called `name` is.
static NSString *kind_of(NSString *name) {
    if ([name hasPrefix:@"utun"] || [name hasPrefix:@"ppp"] || [name hasPrefix:@"ipsec"]) return @"VPN";
    NSArray *all = CFBridgingRelease(SCNetworkInterfaceCopyAll());
    for (id each in all) {
        SCNetworkInterfaceRef i = (__bridge SCNetworkInterfaceRef)each;
        if (![(__bridge NSString *)SCNetworkInterfaceGetBSDName(i) isEqualToString:name]) continue;
        CFStringRef type = SCNetworkInterfaceGetInterfaceType(i);
        if (type && CFEqual(type, kSCNetworkInterfaceTypeIEEE80211)) return @"Wi-Fi";
        if (type && CFEqual(type, kSCNetworkInterfaceTypeEthernet)) return @"Ethernet";
    }
    return @"";
}

static NSString *address(void) {
    NSString *own = own_address(AF_INET) ?: own_address(AF_INET6);
    if (!own) return @"";
    NSString *name = @"";
    struct ifaddrs *all = NULL;
    if (getifaddrs(&all) != 0) all = NULL;
    for (struct ifaddrs *a = all; a; a = a->ifa_next) {
        int family = a->ifa_addr ? a->ifa_addr->sa_family : 0;
        if (family != AF_INET && family != AF_INET6) continue;
        const void *bytes = family == AF_INET ? (const void *)&((struct sockaddr_in *)a->ifa_addr)->sin_addr : (const void *)&((struct sockaddr_in6 *)a->ifa_addr)->sin6_addr;
        char text[INET6_ADDRSTRLEN];
        if (inet_ntop(family, bytes, text, sizeof text) && [own isEqualToString:@(text)]) name = @(a->ifa_name);
    }
    if (all) freeifaddrs(all);
    return [NSString stringWithFormat:@"%@\t%@", own, kind_of(name)];
}

static NSString *battery(void) {
    id info = CFBridgingRelease(IOPSCopyPowerSourcesInfo());
    if (!info) return @"";
    NSArray *all = CFBridgingRelease(IOPSCopyPowerSourcesList((__bridge CFTypeRef)info));
    for (id each in all) {
        NSDictionary *d = (__bridge NSDictionary *)IOPSGetPowerSourceDescription((__bridge CFTypeRef)info, (__bridge CFTypeRef)each);
        if (![d[@kIOPSTypeKey] isEqual:@kIOPSInternalBatteryType]) continue;
        double now = [d[@kIOPSCurrentCapacityKey] doubleValue], most = [d[@kIOPSMaxCapacityKey] doubleValue];
        if (most <= 0) continue;
        bool charging = [d[@kIOPSIsChargingKey] boolValue], mains = [d[@kIOPSPowerSourceStateKey] isEqual:@kIOPSACPowerValue];
        NSNumber *minutes = d[charging ? @kIOPSTimeToFullChargeKey : @kIOPSTimeToEmptyKey];
        NSString *state = charging ? @"charging" : !mains ? @"battery" : [d[@kIOPSIsChargedKey] boolValue] ? @"full" : @"mains";
        return [NSString stringWithFormat:@"%.0f\t%@\t%d", now / most * 100, state, minutes ? minutes.intValue : -1];
    }
    return @"";
}

// The free space that Finder tells, with what macOS would clear away when it is needed.
static NSString *storage(void) {
    NSDictionary *d = [[NSURL fileURLWithPath:NSHomeDirectory()] resourceValuesForKeys:@[NSURLVolumeAvailableCapacityForImportantUsageKey, NSURLVolumeAvailableCapacityKey, NSURLVolumeTotalCapacityKey] error:NULL];
    long long open = [d[NSURLVolumeAvailableCapacityForImportantUsageKey] longLongValue];
    if (open <= 0) open = [d[NSURLVolumeAvailableCapacityKey] longLongValue];
    return [NSString stringWithFormat:@"%lld\t%lld", open, [d[NSURLVolumeTotalCapacityKey] longLongValue]];
}

// What Activity Monitor calls Memory Used.
static NSString *memory(void) {
    vm_statistics64_data_t v;
    mach_msg_type_number_t n = HOST_VM_INFO64_COUNT;
    mach_port_t host = mach_host_self();
    kern_return_t got = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&v, &n);
    mach_port_deallocate(mach_task_self(), host);
    if (got != KERN_SUCCESS) return @"";
    unsigned long long pages = (unsigned long long)v.internal_page_count - v.purgeable_count + v.wire_count + v.compressor_page_count;
    return [NSString stringWithFormat:@"%llu\t%llu", pages * vm_kernel_page_size, NSProcessInfo.processInfo.physicalMemory];
}

static NSString *text_of(const char *name) {
    char text[256];
    size_t size = sizeof text;
    return sysctlbyname(name, text, &size, NULL, 0) == 0 ? (@(text) ?: @"") : @"";
}

// Writes fact number `which`, in parts that are apart by tabs, and returns the length.
uint64_t bloodcast_machine(uint64_t which, uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSString *text = @"";
        switch (which) {
            case 0: text = address(); break;
            case 1: text = battery(); break;
            case 2: text = storage(); break;
            case 3: text = memory(); break;
            case 4: {
                struct timeval boot = {0, 0}, now;
                size_t size = sizeof boot;
                if (sysctlbyname("kern.boottime", &boot, &size, NULL, 0) == 0 && gettimeofday(&now, NULL) == 0) text = [NSString stringWithFormat:@"%ld", (long)(now.tv_sec - boot.tv_sec)];
                break;
            }
            case 5: {
                NSOperatingSystemVersion v = NSProcessInfo.processInfo.operatingSystemVersion;
                NSString *last = v.patchVersion > 0 ? [NSString stringWithFormat:@".%ld", (long)v.patchVersion] : @"";
                text = [NSString stringWithFormat:@"macOS %ld.%ld%@ (%@)\t%@", (long)v.majorVersion, (long)v.minorVersion, last, text_of("kern.osversion"), text_of("machdep.cpu.brand_string")];
                break;
            }
            default: {
                char host[256] = "";
                gethostname(host, sizeof host - 1);
                NSString *name = CFBridgingRelease(SCDynamicStoreCopyComputerName(NULL, NULL));
                text = [NSString stringWithFormat:@"%@\t%@", name.length ? name : @(host), name.length ? @(host) : @""];
            }
        }
        return bloodcast_put_text(text, out, cap);
    }
}
