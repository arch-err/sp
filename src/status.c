#define _GNU_SOURCE
#include "sp.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static bool read_value(const char *root, const char *device, const char *field, char *value, size_t size) {
    char path[PATH_MAX];
    int length = snprintf(path, sizeof(path), "%s/%s/%s", root, device, field);
    if (length < 0 || (size_t)length >= sizeof(path)) return false;
    FILE *file = fopen(path, "re");
    if (!file) return false;
    bool result = fgets(value, (int)size, file) != NULL;
    fclose(file);
    if (result) value[strcspn(value, "\r\n")] = 0;
    return result;
}

static void battery_read(struct system_status *status, const char *root) {
    status->battery = -1; status->charging = false;
    DIR *directory = opendir(root);
    if (!directory) return;
    struct dirent *entry;
    while ((entry = readdir(directory))) {
        char value[64];
        if (entry->d_name[0] == '.' || !read_value(root, entry->d_name, "type", value, sizeof(value)) || strcmp(value, "Battery")) continue;
        if (read_value(root, entry->d_name, "scope", value, sizeof(value)) && !strcmp(value, "Device")) continue;
        if (read_value(root, entry->d_name, "present", value, sizeof(value)) && !strcmp(value, "0")) continue;
        if (!read_value(root, entry->d_name, "capacity", value, sizeof(value))) continue;
        char *end = NULL;
        long percentage = strtol(value, &end, 10);
        if (end == value || *end || percentage < 0 || percentage > 100) continue;
        status->battery = (int)percentage;
        status->charging = read_value(root, entry->d_name, "status", value, sizeof(value)) && !strcmp(value, "Charging");
        break;
    }
    closedir(directory);
}

static bool default_route(const char *name) {
    char line[512], device[IF_NAMESIZE];
    FILE *file = fopen("/proc/net/route", "re");
    if (file) {
        while (fgets(line, sizeof(line), file)) {
            unsigned long destination, gateway, flags, mask;
            unsigned int refs, uses, metric;
            if (sscanf(line, "%15s %lx %lx %lx %u %u %u %lx", device, &destination, &gateway, &flags, &refs, &uses, &metric, &mask) == 8 &&
                !strcmp(device, name) && destination == 0 && mask == 0 && (flags & 1) && !(flags & 0x200)) {
                fclose(file); return true;
            }
        }
        fclose(file);
    }
    file = fopen("/proc/net/ipv6_route", "re");
    if (!file) return false;
    while (fgets(line, sizeof(line), file)) {
        char destination[33], source[33], gateway[33];
        unsigned int prefix, source_prefix, metric, refs, uses, flags;
        if (sscanf(line, "%32s %x %32s %x %32s %x %x %x %x %15s", destination, &prefix, source, &source_prefix, gateway, &metric, &refs, &uses, &flags, device) == 10 &&
            !strcmp(device, name) && prefix == 0 && !strcmp(destination, "00000000000000000000000000000000") && (flags & 1) && !(flags & 0x200)) {
            fclose(file); return true;
        }
    }
    fclose(file);
    return false;
}

static bool usable_address(const struct sockaddr *address) {
    if (address->sa_family == AF_INET) {
        uint32_t ip = ntohl(((const struct sockaddr_in *)address)->sin_addr.s_addr);
        return ip != 0 && (ip >> 24) != 127 && (ip >> 16) != 0xa9fe;
    }
    if (address->sa_family == AF_INET6) {
        const struct in6_addr *ip = &((const struct sockaddr_in6 *)address)->sin6_addr;
        return !IN6_IS_ADDR_UNSPECIFIED(ip) && !IN6_IS_ADDR_LOOPBACK(ip) && !IN6_IS_ADDR_LINKLOCAL(ip);
    }
    return false;
}

static void network_read(struct system_status *status) {
    status->network = NETWORK_OFFLINE; status->wifi = false;
    struct ifaddrs *interfaces = NULL;
    if (getifaddrs(&interfaces)) return;
    int best = 0;
    for (struct ifaddrs *iface = interfaces; iface; iface = iface->ifa_next) {
        if (!iface->ifa_addr || !(iface->ifa_flags & IFF_UP) || !(iface->ifa_flags & IFF_RUNNING) ||
            (iface->ifa_flags & IFF_LOOPBACK) || !usable_address(iface->ifa_addr)) continue;
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "/sys/class/net/%s/device", iface->ifa_name);
        bool physical = access(path, F_OK) == 0;
        bool routed = default_route(iface->ifa_name);
        // Ignore isolated container bridges and virtual links with no default
        // route. A physical LAN without a default route is still a local link.
        int score = routed ? 2 : physical ? 1 : 0;
        if (score <= best) continue;
        best = score;
        status->network = routed ? NETWORK_CONNECTED : NETWORK_LOCAL;
        snprintf(path, sizeof(path), "/sys/class/net/%s/wireless", iface->ifa_name);
        status->wifi = access(path, F_OK) == 0;
    }
    freeifaddrs(interfaces);
}

void status_refresh(struct system_status *status) {
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time)) return;
    if (status->updated && time.tv_sec - status->updated < 3) return;
    battery_read(status, "/sys/class/power_supply");
    network_read(status);
    status->updated = time.tv_sec;
}

int status_format(const struct system_status *status, bool icons, char *output, size_t size) {
    const char *network = status->network == NETWORK_CONNECTED ? "Connected" : status->network == NETWORK_LOCAL ? "Local" : "Offline";
    const char *link = status->network == NETWORK_OFFLINE ? "" : status->wifi ? "" : "";
    int cells = 0;
    char battery[64] = "";
    if (status->battery >= 0) {
        static const char *levels[] = { "", "", "", "", "" };
        int level = status->battery <= 10 ? 0 : status->battery <= 35 ? 1 : status->battery <= 65 ? 2 : status->battery <= 90 ? 3 : 4;
        const char *icon = icons ? levels[level] : "BAT";
        snprintf(battery, sizeof(battery), "%s%s%s%d%%   ", icon, status->charging ? "+" : "", icons ? "  " : " ", status->battery);
        cells = (icons ? 1 : 3) + (status->charging ? 1 : 0) + (icons ? 2 : 1) + (status->battery == 100 ? 3 : status->battery >= 10 ? 2 : 1) + 1 + 3;
    }
    snprintf(output, size, "%s%s%s%s", battery, icons ? link : "", icons ? "  " : "", network);
    return cells + (icons ? 3 : 0) + (int)strlen(network);
}
