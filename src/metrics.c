#define _GNU_SOURCE
#include "sp.h"
#include <stdio.h>
#include <time.h>

static bool cpu_read(const char *path, unsigned long long *total, unsigned long long *idle) {
    FILE *file = fopen(path, "re");
    if (!file) return false;
    unsigned long long user, nice, system, idle_time, iowait, irq, softirq, steal;
    int fields = fscanf(file, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &system, &idle_time, &iowait, &irq, &softirq, &steal);
    fclose(file);
    if (fields != 8) return false;
    // Guest time is already included in user/nice; counting it again inflates CPU.
    *total = user + nice + system + idle_time + iowait + irq + softirq + steal;
    *idle = idle_time + iowait;
    return true;
}

static double cpu_sample(struct metrics *metrics, unsigned long long total, unsigned long long idle) {
    double usage = -1;
    if (metrics->baseline && total > metrics->previous_total && idle >= metrics->previous_idle) {
        unsigned long long elapsed = total - metrics->previous_total;
        unsigned long long waiting = idle - metrics->previous_idle;
        usage = waiting >= elapsed ? 0 : 100.0 * (double)(elapsed - waiting) / (double)elapsed;
    }
    metrics->previous_total = total; metrics->previous_idle = idle; metrics->baseline = true;
    return usage;
}

static double memory_read(const char *path) {
    FILE *file = fopen(path, "re");
    if (!file) return -1;
    char line[256];
    unsigned long long total = 0, available = 0;
    bool found_available = false;
    while (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "MemTotal: %llu kB", &total) == 1) continue;
        if (sscanf(line, "MemAvailable: %llu kB", &available) == 1) found_available = true;
    }
    fclose(file);
    if (!total || !found_available || available > total) return -1;
    return 100.0 * (double)(total - available) / (double)total;
}

void metrics_refresh(struct metrics *metrics) {
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time)) return;
    if (metrics->updated && time.tv_sec <= metrics->updated) return;
    if (metrics->updated && time.tv_sec - metrics->updated > 5) {
        metrics->count = metrics->next = 0;
        metrics->baseline = false;
    }
    unsigned long long total, idle;
    double cpu = -1;
    if (cpu_read("/proc/stat", &total, &idle)) cpu = cpu_sample(metrics, total, idle);
    else metrics->baseline = false;
    metrics->cpu[metrics->next] = cpu;
    metrics->memory[metrics->next] = memory_read("/proc/meminfo");
    metrics->next = (metrics->next + 1) % SP_METRIC_SAMPLES;
    if (metrics->count < SP_METRIC_SAMPLES) ++metrics->count;
    metrics->updated = time.tv_sec;
}
