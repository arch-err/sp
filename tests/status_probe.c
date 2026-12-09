#define _GNU_SOURCE
#include "../src/status.c"

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    struct system_status status = { 0 };
    battery_read(&status, argv[1]);
    char text[128];
    int cells = status_format(&status, false, text, sizeof(text));
    printf("%d|%d|%d|%s\n", status.battery, status.charging, cells, text);
    // Container/loopback/link-local addresses must not imply connectivity.
    const char *rejected[] = { "0.0.0.0", "127.0.0.1", "169.254.1.1" };
    struct sockaddr_in address = { .sin_family = AF_INET };
    for (size_t i = 0; i < sizeof(rejected) / sizeof(*rejected); ++i) {
        if (inet_pton(AF_INET, rejected[i], &address.sin_addr) != 1 || usable_address((struct sockaddr *)&address)) return 2;
    }
    if (inet_pton(AF_INET, "192.168.1.2", &address.sin_addr) != 1 || !usable_address((struct sockaddr *)&address)) return 2;
    return 0;
}
