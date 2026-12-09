#define _GNU_SOURCE
#include "../src/metrics.c"
#include <assert.h>
#include <limits.h>

static void fixture(const char *path, const char *content) {
    FILE *file = fopen(path, "w");
    assert(file);
    assert(fputs(content, file) >= 0);
    assert(fclose(file) == 0);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char path[PATH_MAX];
    assert(snprintf(path, sizeof(path), "%s/proc", argv[1]) < (int)sizeof(path));
    unsigned long long total, idle;
    fixture(path, "cpu 100 20 40 400 10 5 15 10 99 0\n");
    assert(cpu_read(path, &total, &idle));
    assert(total == 600 && idle == 410);
    struct metrics metrics = { 0 };
    assert(cpu_sample(&metrics, total, idle) == -1);
    assert(cpu_sample(&metrics, 700, 460) == 50);
    assert(cpu_sample(&metrics, 800, 460) == 100);
    assert(cpu_sample(&metrics, 900, 560) == 0);
    assert(cpu_sample(&metrics, 900, 560) == -1);
    assert(cpu_sample(&metrics, 100, 50) == -1);
    fixture(path, "cpu invalid\n");
    assert(!cpu_read(path, &total, &idle));
    fixture(path, "MemTotal: 1000 kB\nMemFree: 1 kB\nMemAvailable: 250 kB\n");
    assert(memory_read(path) == 75);
    fixture(path, "MemTotal: 1000 kB\nMemFree: 1 kB\n");
    assert(memory_read(path) == -1);
    fixture(path, "MemTotal: 0 kB\nMemAvailable: 0 kB\n");
    assert(memory_read(path) == -1);
    fixture(path, "MemTotal: 1000 kB\nMemAvailable: 1001 kB\n");
    assert(memory_read(path) == -1);
    return 0;
}
