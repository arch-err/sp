#define _GNU_SOURCE
#include "sp.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#define WHITE "\033[38;2;231;231;231m"
#define MUTED "\033[38;2;145;145;145m"
#define BORDER "\033[38;2;116;116;116m"
#define GREEN "\033[38;2;0;204;0m"
#define RED "\033[38;2;241;109;109m"

void ui_position(int row, int col) { printf("\033[%d;%dH", row > 0 ? row : 1, col > 0 ? col : 1); }
void ui_center(int row, const char *text, int cols) {
    ui_position(row, (cols - (int)strlen(text)) / 2 + 1); fputs(text, stdout);
}

static void line(int row, int col, int width, const char *left, const char *right) {
    ui_position(row, col); fputs(BORDER, stdout); fputs(left, stdout);
    for (int i = 0; i < width - 2; ++i) fputs("─", stdout);
    fputs(right, stdout); fputs(WHITE, stdout);
}

static void box(int row, int col, int width, int height, const char *label) {
    line(row, col, width, "┌", "┐");
    for (int i = 1; i < height - 1; ++i) {
        ui_position(row + i, col); fputs(BORDER "│", stdout);
        ui_position(row + i, col + width - 1); fputs("│" WHITE, stdout);
    }
    line(row + height - 1, col, width, "└", "┘");
    ui_position(row, col + 2); fputs(MUTED, stdout); printf(" %s ", label); fputs(WHITE, stdout);
}

void ui_clear(struct app *app) {
    (void)app;

    fputs("\033[0m\033[48;2;0;0;0m\033[2J\033[H", stdout);
}

static void sparkline(const struct metrics *metrics, const double *samples, int columns) {
    static const char *blocks[] = { "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█" };
    unsigned int visible = metrics->count < (unsigned int)columns ? metrics->count : (unsigned int)columns;
    for (int i = 0; i < columns - (int)visible; ++i) fputc(' ', stdout);
    unsigned int start = (metrics->next + SP_METRIC_SAMPLES - visible) % SP_METRIC_SAMPLES;
    for (unsigned int i = 0; i < visible; ++i) {
        double value = samples[(start + i) % SP_METRIC_SAMPLES];
        if (value < 0) { fputc(' ', stdout); continue; }
        unsigned int level = (unsigned int)(value * 7 / 100);
        fputs(blocks[level > 7 ? 7 : level], stdout);
    }
}

static void metric_row(struct app *app, int row, int columns, const char *icon, const char *label, const double *samples) {
    const struct metrics *metrics = &app->metrics;
    double latest = metrics->count ? samples[(metrics->next + SP_METRIC_SAMPLES - 1) % SP_METRIC_SAMPLES] : -1;
    char value[8] = " --%";
    if (latest >= 0) snprintf(value, sizeof(value), "%3.0f%%", latest);
    ui_position(row, (app->screen.cols - columns) / 2 + 1);
    printf(MUTED "%s  %s " WHITE "%s  " MUTED, app->screen.graphics ? icon : " ", label, value);
    sparkline(metrics, samples, columns - 13);
    fputs(WHITE, stdout);
}

void ui_render(struct app *app) {
    struct screen *screen = &app->screen;
    screen_size(screen);
    fputs("\033[?2026h\033[?25l", stdout);
    ui_clear(app);
    if (screen->cols < 40 || screen->rows < 24) {
        fputs(WHITE, stdout);
        if (screen->cols >= 20 && screen->rows >= 3) {
            ui_center(screen->rows / 2, "Enlarge terminal", screen->cols);
            ui_center(screen->rows / 2 + 1, "Minimum 40 x 24", screen->cols);
        }
        goto finish;
    }
    time_t now = time(NULL); struct tm local;
    localtime_r(&now, &local);
    char clock[6], padded_clock[8], date[80];
    strftime(clock, sizeof(clock), "%H:%M", &local);
    snprintf(padded_clock, sizeof(padded_clock), " %s ", clock);
    char weekday[24], month[24];
    strftime(weekday, sizeof(weekday), "%A", &local);
    strftime(month, sizeof(month), "%B", &local);
    snprintf(date, sizeof(date), "%s, %d %s", weekday, local.tm_mday, month);
    int clock_row = screen->rows / 8 + 1;
    if (screen->dec_clock) {
        // DEC double-height rows have half as many addressable columns.
        int col = (screen->cols / 2 - 7) / 2 + 1;
        ui_position(clock_row, col); printf("\033#3%s", padded_clock);
        ui_position(clock_row + 1, col); printf("\033#4%s", padded_clock);
    } else if (!screen->graphics || graphics_clock(screen, padded_clock, clock_row, (screen->cols - SP_CLOCK_COLUMNS) / 2 + 1)) {
        fputs(WHITE, stdout); ui_center(clock_row, padded_clock, screen->cols);
    }
    fputs(MUTED, stdout); ui_center(clock_row + 3, date, screen->cols); fputs(WHITE, stdout);
    int middle = screen->rows / 2 + 1, width = 30, col = (screen->cols - width) / 2 + 1;
    if (app->locked) {
        int photo_rows = screen->graphics ? screen->avatar_rows : 1;
        if (screen->graphics && !screen->image_uploaded) (void)graphics_avatar(screen);
        if (screen->graphics && screen->image_uploaded)
            graphics_place(SP_AVATAR_ID, middle - photo_rows / 2, (screen->cols - screen->avatar_cols) / 2 + 1,
                           screen->avatar_cols, photo_rows);
        int name_row = middle + photo_rows / 2 + (screen->rows < 28 ? 1 : 2);
        ui_center(name_row, "arch-err", screen->cols);
        int input_row = name_row + (screen->rows < 28 ? 2 : 3);
        box(input_row, col, width, 3, "Password");
        unsigned int visible = app->dots > (unsigned int)(width - 7) ? (unsigned int)(width - 7) : app->dots;
        int dot_col = col + 2;
        ui_position(input_row + 1, dot_col); fputs(GREEN, stdout);
        for (unsigned int i = 0; i < visible; ++i) fputs("•", stdout);
        fputs(WHITE, stdout);
        ui_position(input_row + 1, col + width - 3); fputs(MUTED "↵" WHITE, stdout);
        if (*app->message) {
            fputs(app->busy ? MUTED : RED, stdout);
            ui_center(input_row + 4, app->message, screen->cols);
        }
        ui_position(input_row + 1, dot_col + (int)visible);
        if (!app->busy && !app->blocked && app->worker > 0 && app->worker_ready) fputs("\033[?25h", stdout);
    } else {
        int row = middle - 1;
        metrics_refresh(&app->metrics);
        int graph_row = clock_row + 5;
        if (graph_row + 2 < row) {
            int columns = screen->cols - 4 < 43 ? screen->cols - 4 : 43;
            metric_row(app, graph_row, columns, "", "CPU", app->metrics.cpu);
            metric_row(app, graph_row + (graph_row + 3 < row ? 2 : 1), columns, "󰍛", "RAM", app->metrics.memory);
        }
        box(row, col, width, 6, "Session");
        for (unsigned int i = 0; i < 2; ++i) {
            ui_position(row + 2 + (int)i, col + 2);
            printf("%s%s" WHITE, i == app->selected ? GREEN : MUTED, i == app->selected ? "›" : " ");
            printf("  %s%s" WHITE, i == app->selected ? WHITE : MUTED, i == 0 ? "Hyprland" : "Shell");
        }
        if (*app->message) { fputs(MUTED, stdout); ui_center(row + 8, app->message, screen->cols); }
    }
finish:
    if (screen->cols >= 40 && screen->rows >= 24) {
        status_refresh(&app->status);
        char footer[128];
        int cells = status_format(&app->status, screen->graphics, footer, sizeof(footer));
        // Keep the password cursor exactly where input left it.
        fputs("\0337", stdout);
        ui_position(screen->rows, screen->cols - cells - 1);
        fputs(MUTED, stdout); fputs(footer, stdout);
        fputs("\0338", stdout);
    }
    fputs("\033[0m\033[?2026l", stdout);
    fflush(stdout);
}
