#ifndef SP_H
#define SP_H
#define _GNU_SOURCE
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include <termios.h>
#include <time.h>

#define SP_PASSWORD_MAX 512
#define SP_AVATAR_ID 730001
#define SP_CLOCK_ID 730002
#define SP_CLOCK_COLUMNS 14
#define SP_METRIC_SAMPLES 60

enum auth_event_type { AUTH_READY = 1, AUTH_COUNT, AUTH_BUSY, AUTH_FAILURE, AUTH_UNAVAILABLE, AUTH_BLOCKED };
struct auth_event { unsigned int type, count; };

struct screen {
    int cols, rows, cell_width, cell_height;
    bool graphics, dec_clock, image_uploaded;
    int avatar_cols, avatar_rows;
    char clock_value[8];
};
enum network_state { NETWORK_OFFLINE, NETWORK_LOCAL, NETWORK_CONNECTED };
struct system_status {
    int battery;
    bool charging, wifi;
    enum network_state network;
    time_t updated;
};

struct metrics {
    double cpu[SP_METRIC_SAMPLES], memory[SP_METRIC_SAMPLES];
    unsigned int next, count;
    unsigned long long previous_total, previous_idle;
    bool baseline;
    time_t updated;
};

struct app {
    struct screen screen;
    struct system_status status;
    struct metrics metrics;
    struct termios original;
    bool raw, locked, busy, blocked, quit, worker_ready;
    unsigned int dots, selected, failures;
    pid_t worker;
    int worker_fd;
    long long retry_at, auth_started;
    char message[160];
    char username[256];
    char shell[1024];
    char helper[4096];
};

void metrics_refresh(struct metrics *metrics);

void status_refresh(struct system_status *status);
int status_format(const struct system_status *status, bool icons, char *output, size_t size);

int graphics_avatar(struct screen *screen);
int graphics_clock(struct screen *screen, const char *clock, int row, int col);
void graphics_place(int id, int row, int col, int cols, int rows);
void graphics_delete(void);
void screen_size(struct screen *screen);
void ui_render(struct app *app);
void ui_clear(struct app *app);
void ui_position(int row, int col);
void ui_center(int row, const char *text, int cols);
#endif
