/* hud: the F1 debug overlay. A pure layout from smoothed frame statistics into its own screen-space
 * grid (never the scrolled world grid, never the hash). Three modes cycle on F1: off, a compact fps
 * line top right, the full panel top left with a key legend along the bottom edge. */
#ifndef HUD_H
#define HUD_H
#include <stdbool.h>
#include <stdint.h>

#include "clock.h"
#include "grid.h"

#define HUD_HISTORY 120    /* frames in the sparkline */
#define HUD_BUDGET_MS 4.0f /* the whole-frame CPU budget the bar and colours judge against */
#define HUD_SPARK_LEVELS 8 /* block glyphs ▁..█ */
#define HUD_BAR_W 28       /* cells in the work bar */
#define HUD_KEY_LINES 2    /* the debug keys, above the legend */
#define HUD_KEY_LINE_CHARS 160

typedef enum { HUD_OFF, HUD_COMPACT, HUD_FULL, HUD_MODE_COUNT } HudMode;

typedef struct { /* one display frame's measurements, ms */
    float frame_ms, step_ms, draw_ms, upload_ms, gpu_ms;
} HudSample;

typedef struct { /* smoothed over 0.5 s, plus the recent work-per-frame history */
    float fps, frame_ms, step_ms, draw_ms, upload_ms, gpu_ms;
    float history_ms[HUD_HISTORY]; /* step + draw + upload per frame, a ring */
    int32_t head, filled;
} HudStats;

typedef struct { /* what the panel shows that is not a timing */
    const char *renderer, *gl_version, *view_name;
    float display_period_ms; /* 1000 / display Hz: what a vsynced frame should take */
    float cols_per_m, hero_x_m, hero_y_m, hero_mps;
    const char *sword_move; /* what she does with her sword */
    float best_tip_mps;     /* how fast its tip got in her last cut */
    uint32_t step, seed;
    float sim_time_s;
    int32_t entities;
    const char *scene_name, *pace;
    ClockTime time;
    int32_t day_of_year;
    float time_scale;                                  /* calendar seconds per second */
    float sun_lux, sky_lux, moon_lux;                  /* each on level ground */
    float sun_height_deg, moon_height_deg;             /* above the horizon */
    float moon_lit;                                    /* 0 new .. 1 full */
    char key_lines[HUD_KEY_LINES][HUD_KEY_LINE_CHARS]; /* "" is no line */
} HudInfo;

extern const Rgb HUD_GOOD, HUD_WARN, HUD_BAD;

void hud_stats_init(HudStats *s);
void hud_stats_record(HudStats *s, HudSample sample);
float hud_stats_work_ms(const HudStats *s); /* smoothed step + draw + upload */
float hud_stats_worst_ms(const HudStats *s,
                         int32_t *out_age); /* worst in the history, frames ago */
void hud_draw(Grid *g, HudMode mode, const HudStats *s, const HudInfo *info);

/* a bordered, titled plate for whatever else draws on the overlay grid (the pause menu) */
typedef struct {
    int32_t col, row, w, h;
} HudBox;
void hud_panel(Grid *g, HudBox box, const char *title);

/* the pure pieces, exposed for the tests */
int32_t hud_bar_cells(float value_ms, float budget_ms, int32_t width); /* filled cells, 0..width */
Rgb hud_budget_colour(float value_ms,
                      float budget_ms); /* green under half, amber under, red over */
Rgb hud_frame_colour(float frame_ms,
                     float period_ms);    /* green near the period, red past twice it */
int32_t hud_panel_end_row(const Grid *g); /* the first row under the full panel, 0 without it */
int32_t hud_panel_end_col(const Grid *g); /* the first column right of it, 0 without it */
int32_t hud_spark_level(float value_ms, float scale_ms); /* 0 for 0, else 1..HUD_SPARK_LEVELS */
#endif
