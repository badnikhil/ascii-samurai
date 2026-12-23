#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define EMA_TAU_MS 500.0f /* smoothing time constant */
#define MS_PER_S 1000.0f
#define PANEL_COL 1
#define PANEL_ROW 1
#define PANEL_W 56
#define INNER_COL (PANEL_COL + 2)       /* first text column inside the border */
#define LEFT_VALUE_END (PANEL_COL + 26) /* right edge of the left column's values (exclusive) */
#define RIGHT_LABEL_COL (PANEL_COL + 29)
#define RIGHT_VALUE_END (PANEL_COL + PANEL_W - 2)
#define BAR_COL (INNER_COL + 6)
#define SPARK_W 40
#define FRAMES_PER_SPARK_CELL (HUD_HISTORY / SPARK_W)
#define COMPACT_W 20
#define TEXT_CHARS 48
#define WARN_FRACTION 0.5f     /* of the budget: amber from here */
#define FRAME_GOOD_FACTOR 1.1f /* of the display period: green up to here */
#define FRAME_BAD_FACTOR 2.0f

const Rgb HUD_GOOD = { 90, 205, 110 };
const Rgb HUD_WARN = { 240, 190, 70 };
const Rgb HUD_BAD = { 245, 80, 70 };
static const Rgb PLATE = { 6, 8, 12 }; /* added to 30 % of the world behind the panel */
static const Rgb BORDER = { 125, 135, 155 };
static const Rgb HEADING = { 255, 170, 60 };
static const Rgb LABEL = { 135, 140, 155 };
static const Rgb VALUE = { 225, 228, 236 };
static const Rgb LEGEND = { 120, 125, 140 };
static const char *LEGEND_TEXT =
    "WASD move   Shift run   Space jump   V view   Z zoom   F1 hud   F11 fullscreen   Esc quit";

typedef struct { /* where the full panel is being drawn */
    Grid *g;
    int32_t row;
} Panel;

static void ema(float *mean, float sample, float k);
static void draw_full(Grid *g, const HudStats *s, const HudInfo *info);
static void draw_compact(Grid *g, const HudStats *s, const HudInfo *info);
static void date_rows(Panel *p, const HudInfo *info);
static void draw_legend(Grid *g, const HudInfo *info);
static void key_line(Grid *g, int32_t row, const char *text);
static void plate_rows(Grid *g, int32_t col, int32_t row, int32_t w, int32_t h);
static void border(Grid *g, int32_t col, int32_t row, int32_t w, int32_t h, const char *title);
static void heading(Panel *p, const char *title);
static void pair_row(Panel *p, const char *l1, const char *v1, Rgb c1, const char *l2,
                     const char *v2, Rgb c2);
static void wide_row(Panel *p, const char *label, const char *value, Rgb colour);
static void bar_row(Panel *p, float work_ms);
static void spark_row(Panel *p, const HudStats *s);
static void text_right(Grid *g, int32_t end_col, int32_t row, const char *text, Rgb colour);
static void fmt_ms(char *out, size_t n, float ms);

void hud_stats_init(HudStats *s) {
    memset(s, 0, sizeof *s);
}

void hud_stats_record(HudStats *s, HudSample sample) {
    float work = sample.step_ms + sample.draw_ms + sample.upload_ms;
    s->history_ms[s->head] = work;
    s->head = (s->head + 1) % HUD_HISTORY;
    if (s->filled < HUD_HISTORY) {
        s->filled++;
    }
    float k = s->filled == 1 ? 1.0f : 1 - expf(-sample.frame_ms / EMA_TAU_MS);
    ema(&s->frame_ms, sample.frame_ms, k);
    ema(&s->step_ms, sample.step_ms, k);
    ema(&s->draw_ms, sample.draw_ms, k);
    ema(&s->upload_ms, sample.upload_ms, k);
    ema(&s->gpu_ms, sample.gpu_ms, k);
    s->fps = s->frame_ms > 0 ? MS_PER_S / s->frame_ms : 0;
}

float hud_stats_work_ms(const HudStats *s) {
    return s->step_ms + s->draw_ms + s->upload_ms;
}

float hud_stats_worst_ms(const HudStats *s, int32_t *out_age) {
    float worst = 0;
    *out_age = 0;
    for (int32_t age = 0; age < s->filled; age++) {
        int32_t i = (s->head - 1 - age + HUD_HISTORY) % HUD_HISTORY;
        if (s->history_ms[i] > worst) {
            worst = s->history_ms[i];
            *out_age = age;
        }
    }
    return worst;
}

void hud_draw(Grid *g, HudMode mode, const HudStats *s, const HudInfo *info) {
    grid_clear(g);
    if (mode == HUD_COMPACT) {
        draw_compact(g, s, info);
    } else if (mode == HUD_FULL) {
        draw_full(g, s, info);
        draw_legend(g, info);
    }
}

int32_t hud_bar_cells(float value_ms, float budget_ms, int32_t width) {
    if (value_ms <= 0 || budget_ms <= 0) {
        return 0;
    }
    float cells = value_ms / budget_ms * (float)width;
    int32_t n = (int32_t)(cells + 0.5f);
    return n > width ? width : n;
}

Rgb hud_budget_colour(float value_ms, float budget_ms) {
    if (value_ms < budget_ms * WARN_FRACTION) {
        return HUD_GOOD;
    }
    return value_ms < budget_ms ? HUD_WARN : HUD_BAD;
}

Rgb hud_frame_colour(float frame_ms, float period_ms) {
    if (frame_ms <= period_ms * FRAME_GOOD_FACTOR) {
        return HUD_GOOD;
    }
    return frame_ms <= period_ms * FRAME_BAD_FACTOR ? HUD_WARN : HUD_BAD;
}

int32_t hud_spark_level(float value_ms, float scale_ms) {
    if (value_ms <= 0 || scale_ms <= 0) {
        return 0;
    }
    int32_t level = (int32_t)ceilf(value_ms / scale_ms * HUD_SPARK_LEVELS);
    return level > HUD_SPARK_LEVELS ? HUD_SPARK_LEVELS : level;
}

static void ema(float *mean, float sample, float k) {
    *mean += (sample - *mean) * k;
}

static void draw_full(Grid *g, const HudStats *s, const HudInfo *info) {
    char v1[TEXT_CHARS], v2[TEXT_CHARS];
    const int32_t rows = 21;
    plate_rows(g, PANEL_COL, PANEL_ROW, PANEL_W, rows);
    border(g, PANEL_COL, PANEL_ROW, PANEL_W, rows, "F1 DEBUG");
    Panel p = { g, PANEL_ROW + 1 };
    heading(&p, "FRAME");
    snprintf(v1, sizeof v1, "%.0f", (double)s->fps);
    fmt_ms(v2, sizeof v2, s->frame_ms);
    pair_row(&p, "fps", v1, VALUE, "frame", v2,
             hud_frame_colour(s->frame_ms, info->display_period_ms));
    bar_row(&p, hud_stats_work_ms(s));
    spark_row(&p, s);
    heading(&p, "CPU");
    fmt_ms(v1, sizeof v1, s->step_ms);
    fmt_ms(v2, sizeof v2, s->draw_ms);
    pair_row(&p, "sim step", v1, hud_budget_colour(s->step_ms, HUD_BUDGET_MS), "view draw", v2,
             hud_budget_colour(s->draw_ms, HUD_BUDGET_MS));
    fmt_ms(v1, sizeof v1, s->upload_ms);
    pair_row(&p, "upload", v1, hud_budget_colour(s->upload_ms, HUD_BUDGET_MS), "", "", VALUE);
    heading(&p, "GPU");
    fmt_ms(v1, sizeof v1, s->gpu_ms);
    pair_row(&p, "glyph pass", v1, hud_budget_colour(s->gpu_ms, HUD_BUDGET_MS), "GL",
             info->gl_version, VALUE);
    wide_row(&p, "renderer", info->renderer, VALUE);
    heading(&p, "VIEW");
    snprintf(v1, sizeof v1, "%s", info->view_name);
    snprintf(v2, sizeof v2, "%.0f cells/m", (double)info->cols_per_m);
    pair_row(&p, "projection", v1, VALUE, "zoom", v2, VALUE);
    snprintf(v1, sizeof v1, "%.1f  %.1f m", (double)info->cam_x_m, (double)info->cam_y_m);
    pair_row(&p, "camera", v1, VALUE, "", "", VALUE);
    heading(&p, "WORLD");
    snprintf(v1, sizeof v1, "%u", info->step);
    snprintf(v2, sizeof v2, "%.1f s", (double)info->sim_time_s);
    pair_row(&p, "step", v1, VALUE, "sim time", v2, VALUE);
    snprintf(v1, sizeof v1, "%d", info->entities);
    snprintf(v2, sizeof v2, "%u", info->seed);
    pair_row(&p, "entities", v1, VALUE, "seed", v2, VALUE);
    pair_row(&p, "scene", info->scene_name, VALUE, "pace", info->pace, VALUE);
    date_rows(&p, info);
}

/* the calendar, and the sun and the moon it puts in the sky */
static void date_rows(Panel *p, const HudInfo *info) {
    static const char *const MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    char v1[TEXT_CHARS], v2[TEXT_CHARS];
    ClockDate date = clock_date(&info->clock);
    ClockTime time = clock_time_of_day(&info->clock);
    snprintf(v1, sizeof v1, "%d %s (%d) y%d", date.day, MONTHS[date.month - 1],
             info->clock.day_of_year, info->clock.year);
    snprintf(v2, sizeof v2, "%02d:%02d:%02d  x%.0f", time.hour, time.minute, time.second,
             (double)info->clock.time_scale);
    pair_row(p, "date", v1, VALUE, "clock", v2, VALUE);
    snprintf(v1, sizeof v1, "%.1f deg", (double)info->sun_altitude_deg);
    snprintf(v2, sizeof v2, "%.1f deg, %.0f%% lit", (double)info->moon_altitude_deg,
             100 * (double)info->moon_lit);
    pair_row(p, "sun", v1, VALUE, "moon", v2, VALUE);
}

static void draw_compact(Grid *g, const HudStats *s, const HudInfo *info) {
    char text[TEXT_CHARS];
    int32_t col = g->cols - COMPACT_W - 1;
    plate_rows(g, col, 0, COMPACT_W, 1);
    snprintf(text, sizeof text, "%.0f fps", (double)s->fps);
    grid_text(g, (CellPos){ col + 1, 0 }, text, VALUE);
    fmt_ms(text, sizeof text, s->frame_ms);
    text_right(g, col + COMPACT_W - 1, 0, text,
               hud_frame_colour(s->frame_ms, info->display_period_ms));
}

/* the game's keys on the bottom row, the debug keys above them */
static void draw_legend(Grid *g, const HudInfo *info) {
    int32_t row = g->rows - 1;
    key_line(g, row, LEGEND_TEXT);
    for (int32_t i = HUD_KEY_LINES - 1; i >= 0; i--) {
        if (info->key_lines[i]) {
            key_line(g, --row, info->key_lines[i]);
        }
    }
}

static void key_line(Grid *g, int32_t row, const char *text) {
    int32_t len = (int32_t)strlen(text), col = (g->cols - len) / 2;
    plate_rows(g, col - 1, row, len + 2, 1);
    grid_text(g, (CellPos){ col, row }, text, LEGEND);
}

static void plate_rows(Grid *g, int32_t col, int32_t row, int32_t w, int32_t h) {
    Cell plate = cell_glyph(GLYPH_PLATE, PLATE);
    for (int32_t r = row; r < row + h; r++) {
        for (int32_t c = col; c < col + w; c++) {
            grid_put(g, (CellPos){ c, r }, plate);
        }
    }
}

/* ┌─ TITLE ───┐ down to └───┘; the title sits in the top edge in the accent colour */
static void border(Grid *g, int32_t col, int32_t row, int32_t w, int32_t h, const char *title) {
    int32_t right = col + w - 1, bottom = row + h - 1;
    for (int32_t c = col + 1; c < right; c++) {
        grid_put(g, (CellPos){ c, row }, cell_glyph(GLYPH_BOX_H, BORDER));
        grid_put(g, (CellPos){ c, bottom }, cell_glyph(GLYPH_BOX_H, BORDER));
    }
    for (int32_t r = row + 1; r < bottom; r++) {
        grid_put(g, (CellPos){ col, r }, cell_glyph(GLYPH_BOX_V, BORDER));
        grid_put(g, (CellPos){ right, r }, cell_glyph(GLYPH_BOX_V, BORDER));
    }
    grid_put(g, (CellPos){ col, row }, cell_glyph(GLYPH_BOX_TL, BORDER));
    grid_put(g, (CellPos){ right, row }, cell_glyph(GLYPH_BOX_TR, BORDER));
    grid_put(g, (CellPos){ col, bottom }, cell_glyph(GLYPH_BOX_BL, BORDER));
    grid_put(g, (CellPos){ right, bottom }, cell_glyph(GLYPH_BOX_BR, BORDER));
    grid_put(g, (CellPos){ col + 2, row }, cell_of(' ', BORDER));
    grid_text(g, (CellPos){ col + 3, row }, title, HEADING);
    grid_put(g, (CellPos){ col + 3 + (int32_t)strlen(title), row }, cell_of(' ', BORDER));
}

static void heading(Panel *p, const char *title) {
    grid_text(p->g, (CellPos){ INNER_COL, p->row }, title, HEADING);
    p->row++;
}

static void pair_row(Panel *p, const char *l1, const char *v1, Rgb c1, const char *l2,
                     const char *v2, Rgb c2) {
    grid_text(p->g, (CellPos){ INNER_COL, p->row }, l1, LABEL);
    text_right(p->g, LEFT_VALUE_END, p->row, v1, c1);
    grid_text(p->g, (CellPos){ RIGHT_LABEL_COL, p->row }, l2, LABEL);
    text_right(p->g, RIGHT_VALUE_END, p->row, v2, c2);
    p->row++;
}

/* one label, the value right-aligned at the panel's right edge */
static void wide_row(Panel *p, const char *label, const char *value, Rgb colour) {
    grid_text(p->g, (CellPos){ INNER_COL, p->row }, label, LABEL);
    text_right(p->g, RIGHT_VALUE_END, p->row, value, colour);
    p->row++;
}

/* work ████████────────────  1.12 / 4.00 ms */
static void bar_row(Panel *p, float work_ms) {
    char text[TEXT_CHARS];
    int32_t filled = hud_bar_cells(work_ms, HUD_BUDGET_MS, HUD_BAR_W);
    Rgb colour = hud_budget_colour(work_ms, HUD_BUDGET_MS);
    grid_text(p->g, (CellPos){ INNER_COL, p->row }, "work", LABEL);
    for (int32_t i = 0; i < HUD_BAR_W; i++) {
        bool on = i < filled;
        grid_put(p->g, (CellPos){ BAR_COL + i, p->row },
                 cell_glyph(on ? GLYPH_BLOCK_8 : GLYPH_BOX_H, on ? colour : BORDER));
    }
    snprintf(text, sizeof text, "%.2f / %.2f ms", (double)work_ms, (double)HUD_BUDGET_MS);
    text_right(p->g, RIGHT_VALUE_END, p->row, text, colour);
    p->row++;
}

/* the last HUD_HISTORY frames, FRAMES_PER_SPARK_CELL per cell (their max), the worst frame in red
 */
static void spark_row(Panel *p, const HudStats *s) {
    int32_t worst_age;
    float worst = hud_stats_worst_ms(s, &worst_age);
    int32_t worst_cell = SPARK_W - 1 - worst_age / FRAMES_PER_SPARK_CELL;
    for (int32_t cell = 0; cell < SPARK_W; cell++) {
        float peak = 0;
        for (int32_t k = 0; k < FRAMES_PER_SPARK_CELL; k++) {
            int32_t age = (SPARK_W - 1 - cell) * FRAMES_PER_SPARK_CELL + k;
            if (age < s->filled) {
                int32_t i = (s->head - 1 - age + HUD_HISTORY) % HUD_HISTORY;
                peak = fmaxf(peak, s->history_ms[i]);
            }
        }
        int32_t level = hud_spark_level(peak, HUD_BUDGET_MS);
        if (level == 0) {
            continue;
        }
        Rgb colour =
            (cell == worst_cell && worst > 0) ? HUD_BAD : hud_budget_colour(peak, HUD_BUDGET_MS);
        grid_put(p->g, (CellPos){ INNER_COL + cell, p->row },
                 cell_glyph((uint8_t)(GLYPH_BLOCK_1 + level - 1), colour));
    }
    p->row++;
}

static void text_right(Grid *g, int32_t end_col, int32_t row, const char *text, Rgb colour) {
    grid_text(g, (CellPos){ end_col - (int32_t)strlen(text), row }, text, colour);
}

static void fmt_ms(char *out, size_t n, float ms) {
    snprintf(out, n, "%.2f ms", (double)ms);
}
