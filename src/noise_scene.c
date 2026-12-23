#include "noise_scene.h"

#include <math.h>
#include <stdio.h>

#include "noise.h"

#define FEATURE_M 8.0f /* size of the largest blobs: one lattice cell of the base octave */
#define OCTAVES 4
#define PAN_WALK_MPS 10.0f
#define PAN_RUN_MPS 50.0f
#define PROFILE_HEIGHT_M 12.0f /* side view: field value 1 stands this tall */
#define PROFILE_BASE_ROWS 2    /* rows kept under field value 0 */
#define LEVEL_DARK 50.0f       /* brightness of field value 0 and 1 */
#define LEVEL_BRIGHT 235.0f
#define CAPTION_CHARS 120
#define CAPTION_COL 1
#define CAPTION_ROW 4 /* under the three HUD lines */

static const char RAMP[] = " .'`,:;-~+=*%#@";
#define RAMP_LAST ((int32_t)sizeof RAMP - 2)
static const Rgb CAPTION_COLOUR = { 200, 170, 90 };

static void draw_topdown(const NoiseScene *n, float cells_per_metre, Vec2 focus, ViewOut *out);
static void draw_side(const NoiseScene *n, float cells_per_metre, Vec2 focus, ViewOut *out);
static float first_column_m(const Grid *g, float focus_col, float cells_per_metre);
static NoiseRow row_through(const NoiseScene *n, float cells_per_metre, float left_m, float y_m);
static Cell ramp_cell(float value);

void noise_scene_init(NoiseScene *n, uint32_t seed) {
    *n = (NoiseScene){ .seed = seed };
}

void noise_scene_step(NoiseScene *n, const Input *in) {
    float speed_mps = in->run ? PAN_RUN_MPS : PAN_WALK_MPS;
    Vec2 moved = vec2_scale(in->move, speed_mps * SIM_DT_S);
    n->prev_focus = n->focus;
    n->focus = vec2_add(n->focus, moved);
    n->walked_m += vec2_len(moved);
}

void noise_scene_draw(const NoiseScene *n, const Scene *lens, float alpha, ViewOut *out) {
    Vec2 focus = vec2_lerp(n->prev_focus, n->focus, alpha);
    grid_clear(&out->world);
    grid_clear(&out->fine);
    switch (lens->view) {
    case VIEW_TOPDOWN: draw_topdown(n, lens->camera.cells_per_metre, focus, out); break;
    case VIEW_SIDE: draw_side(n, lens->camera.cells_per_metre, focus, out); break;
    case VIEW_KIND_COUNT: break;
    }
}

void noise_scene_draw_caption(const NoiseScene *n, Grid *g) {
    char caption[CAPTION_CHARS];
    snprintf(caption, sizeof caption,
             "fbm2 x%d, %.0f m features, seed %u | x %+.1f m  y %+.1f m | walked %.0f m", OCTAVES,
             (double)FEATURE_M, n->seed, (double)n->focus.x, (double)n->focus.y,
             (double)n->walked_m);
    grid_text(g, (CellPos){ CAPTION_COL, CAPTION_ROW }, caption, CAPTION_COLOUR);
}

float noise_scene_value(const NoiseScene *n, Vec2 at) {
    return fbm2(at.x / FEATURE_M, at.y / FEATURE_M, n->seed, OCTAVES);
}

/* one fbm2_row per screen row, north at the top; the focus is at the centre */
static void draw_topdown(const NoiseScene *n, float cells_per_metre, Vec2 focus, ViewOut *out) {
    Grid *g = &out->world;
    float rows_per_metre = cells_per_metre / CELL_ASPECT;
    float focus_col = focus.x * cells_per_metre, focus_row = -focus.y * rows_per_metre;
    float left_m = first_column_m(g, focus_col, cells_per_metre);
    float top_row = floorf(focus_row) - (float)(g->rows / 2) + 0.5f;
    float *values = out->height_rows;
    out->scroll = (Vec2){ focus_col - floorf(focus_col), focus_row - floorf(focus_row) };
    for (int32_t row = 0; row < g->rows; row++) {
        float y_m = -(top_row + (float)row) / rows_per_metre;
        fbm2_row(values, g->cols, row_through(n, cells_per_metre, left_m, y_m), OCTAVES);
        Cell *cells = g->cells + row * g->cols;
        for (int32_t col = 0; col < g->cols; col++) {
            cells[col] = ramp_cell(values[col]);
        }
    }
}

/* the cross-section at the focus's y: a column as tall as the field value */
static void draw_side(const NoiseScene *n, float cells_per_metre, Vec2 focus, ViewOut *out) {
    Grid *g = &out->world;
    float rows_per_metre = cells_per_metre / CELL_ASPECT, focus_col = focus.x * cells_per_metre;
    float left_m = first_column_m(g, focus_col, cells_per_metre);
    float *values = out->height_rows;
    out->scroll = (Vec2){ focus_col - floorf(focus_col), 0 };
    fbm2_row(values, g->cols, row_through(n, cells_per_metre, left_m, focus.y), OCTAVES);
    int32_t base_row = g->rows - 1 - PROFILE_BASE_ROWS;
    for (int32_t col = 0; col < g->cols; col++) {
        int32_t top = base_row - (int32_t)(values[col] * PROFILE_HEIGHT_M * rows_per_metre);
        Cell cell = ramp_cell(values[col]);
        grid_put(g, (CellPos){ col, top }, cell_of('_', CAPTION_COLOUR));
        for (int32_t row = top + 1; row < g->rows; row++) {
            grid_put(g, (CellPos){ col, row }, cell);
        }
    }
}

/* world x of the centre of grid column 0, with the focus's column at the middle */
static float first_column_m(const Grid *g, float focus_col, float cells_per_metre) {
    return (floorf(focus_col) - (float)(g->cols / 2) + 0.5f) / cells_per_metre;
}

/* the samples of one screen row: a column apart, starting at `left_m`, in lattice cells */
static NoiseRow row_through(const NoiseScene *n, float cells_per_metre, float left_m, float y_m) {
    return (NoiseRow){ left_m / FEATURE_M, y_m / FEATURE_M, 1.0f / (cells_per_metre * FEATURE_M),
                       n->seed };
}

/* denser glyph and brighter grey for a larger value */
static Cell ramp_cell(float value) {
    int32_t step = (int32_t)(value * (float)(RAMP_LAST + 1));
    uint8_t level = (uint8_t)lerpf(LEVEL_DARK, LEVEL_BRIGHT, value);
    return cell_of(RAMP[step > RAMP_LAST ? RAMP_LAST : step], (Rgb){ level, level, level });
}
