#include "ground_debug.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define ROWS_BELOW_SCREEN 8 /* ground rows under the screen that a hill can still lift into it */
#define EDGE_DOT_CELLS 2    /* a tile edge inks every second cell along its length */
#define SIDE_TICK_ROWS 2    /* a tile edge is a tick this many rows deep under the surface */
#define LABEL_CHARS 16
#define STAIN_MIN_BRIGHTNESS 0.35f

static const Rgb LATTICE_COLOUR = { 60, 100, 110 };
static const Rgb LABEL_COLOUR = { 150, 210, 220 };
static const Rgb STAIN_COLOUR = { 235, 170, 60 };
static const char STAIN_RAMP[] = ".:-=+*#%@";

typedef struct { /* one top-down frame of the layer */
    const GroundDebug *debug;
    const Terrain *terrain;
    GroundTopdownFrame frame;
    Grid *out;
    GroundRect awake;               /* the stored part of the active rect */
    int32_t col0, col1, row0, row1; /* the ground cells of the screen that show it */
    float m_per_col, m_per_row;     /* 1 / cpm, 1 / rpm: no division per cell */
} Topdown;

typedef struct { /* one side frame of the layer */
    const GroundDebug *debug;
    const Terrain *terrain;
    GroundSideFrame frame;
    Grid *out;
    GroundRect awake; /* the stored part of the active rect */
} Side;

static void stain_span(float *stain, GroundSpan span, Vec2 centre);
static void catch_up_stain(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void fade_rect(GroundDebug *debug, GroundRect rect, float keep);
static void fade_row(float *restrict cell, int32_t cols, float keep);
static GroundRect awake_rect(const GroundDebug *debug);
static void clip_to_awake(Topdown *t);
static void draw_stain_topdown(const Topdown *t);
static void draw_stain_row(const Topdown *t, GroundSpan span, int32_t span_row);
static void draw_stain_cell(const Topdown *t, GroundCell ground, float stain);
static void draw_north_south_edges(const Topdown *t);
static void draw_east_west_edges(const Topdown *t);
static void draw_corners(const Topdown *t);
static void draw_labels_topdown(const Topdown *t);
static int32_t first_col_east_of(const Topdown *t, int32_t ix);
static int32_t first_row_south_of(const Topdown *t, int32_t iy);
static Vec2 topdown_pos(const Topdown *t, int32_t col, int32_t row);
static CellPos lifted(const Topdown *t, CellPos at);
static void draw_stain_side(const Side *s);
static void draw_ticks_side(const Side *s);
static float side_x(const Side *s, int32_t col);
static int32_t side_surface_row(const Side *s, float x);
static float stain_at(const Side *s, Vec2 pos);
static const GroundTileNote *fresh_note_at(const GroundDebug *debug, GroundCell cell);
static void draw_label(Grid *out, CellPos at, float slept_s);
static Cell stain_cell(float stain);
static int32_t first_dot(int32_t first, float origin);
static int32_t first_cell_past(float edge);
static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi);

bool ground_debug_init(GroundDebug *debug, GroundGrid *grid) {
    *debug = (GroundDebug){ .grid = grid };
    size_t tile_count = (size_t)grid->tile_cols * (size_t)grid->tile_rows;
    debug->stain = ground_field_alloc(grid, sizeof *debug->stain);
    debug->notes = calloc(tile_count, sizeof *debug->notes);
    if (!debug->notes) {
        fprintf(stderr, "ground_debug: cannot allocate the notes of %zu tiles\n", tile_count);
    }
    const GroundLayer layer = { "debug stain", debug, catch_up_stain };
    if (!debug->stain || !debug->notes || !ground_layer_register(grid, layer)) {
        ground_debug_shutdown(debug);
        return false;
    }
    return true;
}

void ground_debug_shutdown(GroundDebug *debug) {
    ground_field_free(debug->stain);
    free(debug->notes);
    *debug = (GroundDebug){ 0 };
}

void ground_debug_stain(GroundDebug *debug, Vec2 centre) {
    const float r = GROUND_STAIN_RADIUS_M;
    const Vec2 min = { centre.x - r, centre.y - r }, max = { centre.x + r, centre.y + r };
    GroundSpans spans = ground_spans(debug->grid, ground_rect_covering(min, max));
    for (int32_t s = 0; s < spans.count; s++) {
        stain_span(debug->stain, spans.span[s], centre);
    }
}

void ground_debug_step(GroundDebug *debug, float calendar_dt_s) {
    fade_rect(debug, debug->grid->active, expf(-calendar_dt_s / GROUND_STAIN_TAU_S));
}

void ground_debug_draw_topdown(const GroundDebug *debug, const Terrain *terrain,
                               GroundTopdownFrame frame, Grid *out_cells) {
    Topdown t = { .debug = debug,
                  .terrain = terrain,
                  .frame = frame,
                  .out = out_cells,
                  .awake = awake_rect(debug),
                  .m_per_col = 1.0f / frame.cpm,
                  .m_per_row = 1.0f / frame.rpm };
    clip_to_awake(&t);
    draw_stain_topdown(&t);
    draw_north_south_edges(&t);
    draw_east_west_edges(&t);
    draw_corners(&t);
    draw_labels_topdown(&t);
}

void ground_debug_draw_side(const GroundDebug *debug, const Terrain *terrain, GroundSideFrame frame,
                            Grid *out_cells) {
    const Side s = { debug, terrain, frame, out_cells, awake_rect(debug) };
    draw_stain_side(&s);
    draw_ticks_side(&s);
}

static void stain_span(float *stain, GroundSpan span, Vec2 centre) {
    const float radius_sq = GROUND_STAIN_RADIUS_M * GROUND_STAIN_RADIUS_M;
    for (int32_t row = 0; row < span.rows; row++) {
        float *cell = stain + ground_span_row(span, row);
        for (int32_t col = 0; col < span.cols; col++) {
            Vec2 at = ground_cell_centre((GroundCell){ span.ix0 + col, span.iy0 + row });
            float dx = at.x - centre.x, dy = at.y - centre.y;
            if (dx * dx + dy * dy <= radius_sq) {
                cell[col] = 1.0f;
            }
        }
    }
}

/* the closed form of ground_debug_step: n steps of exp(-dt / tau) are exp(-n dt / tau) */
static void catch_up_stain(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    GroundDebug *debug = state;
    int32_t tile = ground_tile_index(debug->grid, tile_rect.ix0, tile_rect.iy0);
    debug->notes[tile] = (GroundTileNote){ debug->grid->calendar_s, elapsed_calendar_s };
    debug->wake_count++;
    debug->last_slept_s = elapsed_calendar_s;
    fade_rect(debug, tile_rect, expf(-elapsed_calendar_s / GROUND_STAIN_TAU_S));
}

/* rect must be tile aligned (the active rect, a tile) */
static void fade_rect(GroundDebug *debug, GroundRect rect, float keep) {
    GroundSpans spans = ground_spans(debug->grid, rect);
    for (int32_t s = 0; s < spans.count; s++) {
        for (int32_t row = 0; row < spans.span[s].rows; row++) {
            fade_row(debug->stain + ground_span_row(spans.span[s], row), spans.span[s].cols, keep);
        }
    }
}

/* PERF: whole tiles with a constant inner trip count, so gcc -O2 vectorises it (ground.h) */
static void fade_row(float *restrict cell, int32_t cols, float keep) {
    for (int32_t first = 0; first < cols; first += GROUND_TILE_CELLS) {
        for (int32_t i = first; i < first + GROUND_TILE_CELLS; i++) {
            float faded = cell[i] * keep;
            cell[i] = faded > GROUND_STAIN_GONE ? faded : 0.0f;
        }
    }
}

static GroundRect awake_rect(const GroundDebug *debug) {
    return ground_rect_intersect(debug->grid->active, ground_bounds(debug->grid));
}

static void clip_to_awake(Topdown *t) {
    int32_t last_row = t->out->rows + ROWS_BELOW_SCREEN;
    t->col0 = clamp_i32(first_col_east_of(t, t->awake.ix0), 0, t->out->cols);
    t->col1 = clamp_i32(first_col_east_of(t, t->awake.ix1), 0, t->out->cols);
    t->row0 = clamp_i32(first_row_south_of(t, t->awake.iy1), 0, last_row);
    t->row1 = clamp_i32(first_row_south_of(t, t->awake.iy0), 0, last_row);
}

/* scans the ground cells that the screen shows, and inks only the stained ones */
static void draw_stain_topdown(const Topdown *t) {
    if (t->col1 <= t->col0 || t->row1 <= t->row0) {
        return;
    }
    Vec2 south_west = topdown_pos(t, t->col0, t->row1 - 1);
    Vec2 north_east = topdown_pos(t, t->col1 - 1, t->row0);
    GroundSpans spans = ground_spans(t->debug->grid, ground_rect_covering(south_west, north_east));
    for (int32_t s = 0; s < spans.count; s++) {
        for (int32_t span_row = 0; span_row < spans.span[s].rows; span_row++) {
            draw_stain_row(t, spans.span[s], span_row);
        }
    }
}

static void draw_stain_row(const Topdown *t, GroundSpan span, int32_t span_row) {
    const float *stain = t->debug->stain + ground_span_row(span, span_row);
    for (int32_t i = 0; i < span.cols; i++) {
        if (stain[i] > 0.0f) {
            draw_stain_cell(t, (GroundCell){ span.ix0 + i, span.iy0 + span_row }, stain[i]);
        }
    }
}

/* Every screen cell whose centre lies in the ground cell: no gap and no overlap at any zoom.
 * PERF: one terrain sample per ground cell, not per screen cell: a 30 m trail 28 -> 19 us (make
 * bench, "ground debug draw, topdown"); on a steep slope a cell can sit one row off its ground. */
static void draw_stain_cell(const Topdown *t, GroundCell ground, float stain) {
    const Cell cell = stain_cell(stain);
    const Vec2 centre = ground_cell_centre(ground);
    const float lift_rows = terrain_height(t->terrain, centre.x, centre.y) * t->frame.rise_rpm;
    const int32_t col_end = first_col_east_of(t, ground.ix + 1);
    const int32_t row_end = first_row_south_of(t, ground.iy);
    for (int32_t row = first_row_south_of(t, ground.iy + 1); row < row_end; row++) {
        const int32_t screen_row = ground_floor((float)row - lift_rows);
        for (int32_t col = first_col_east_of(t, ground.ix); col < col_end; col++) {
            grid_put(t->out, (CellPos){ col, screen_row }, cell);
        }
    }
}

static void draw_north_south_edges(const Topdown *t) {
    const GroundRect awake = t->awake;
    const Cell edge = cell_of(':', LATTICE_COLOUR);
    for (int32_t ix = awake.ix0; ix <= awake.ix1; ix += GROUND_TILE_CELLS) {
        int32_t col = first_col_east_of(t, ix);
        if (col >= t->col0 && col < t->col1) {
            int32_t first = first_dot(t->row0, t->frame.origin_row);
            for (int32_t row = first; row < t->row1; row += EDGE_DOT_CELLS) {
                grid_put(t->out, lifted(t, (CellPos){ col, row }), edge);
            }
        }
    }
}

static void draw_east_west_edges(const Topdown *t) {
    const GroundRect awake = t->awake;
    const Cell edge = cell_of('-', LATTICE_COLOUR);
    for (int32_t iy = awake.iy0; iy <= awake.iy1; iy += GROUND_TILE_CELLS) {
        int32_t row = first_row_south_of(t, iy);
        if (row >= t->row0 && row < t->row1) {
            int32_t first = first_dot(t->col0, t->frame.origin_col);
            for (int32_t col = first; col < t->col1; col += EDGE_DOT_CELLS) {
                grid_put(t->out, lifted(t, (CellPos){ col, row }), edge);
            }
        }
    }
}

static void draw_corners(const Topdown *t) {
    const GroundRect awake = t->awake;
    const Cell corner = cell_of('+', LATTICE_COLOUR);
    for (int32_t iy = awake.iy0; iy <= awake.iy1; iy += GROUND_TILE_CELLS) {
        for (int32_t ix = awake.ix0; ix <= awake.ix1; ix += GROUND_TILE_CELLS) {
            CellPos at = { first_col_east_of(t, ix), first_row_south_of(t, iy) };
            if (at.col >= t->col0 && at.col < t->col1 && at.row >= t->row0 && at.row < t->row1) {
                grid_put(t->out, lifted(t, at), corner);
            }
        }
    }
}

/* in the north-west corner of each tile that woke a moment ago */
static void draw_labels_topdown(const Topdown *t) {
    const GroundRect awake = t->awake;
    for (int32_t iy = awake.iy0; iy < awake.iy1; iy += GROUND_TILE_CELLS) {
        for (int32_t ix = awake.ix0; ix < awake.ix1; ix += GROUND_TILE_CELLS) {
            const GroundTileNote *note = fresh_note_at(t->debug, (GroundCell){ ix, iy });
            CellPos at = { first_col_east_of(t, ix) + 1,
                           first_row_south_of(t, iy + GROUND_TILE_CELLS) + 1 };
            if (note && at.col >= t->col0 && at.row >= t->row0 && at.row < t->row1) {
                draw_label(t->out, lifted(t, at), note->slept_s);
            }
        }
    }
}

/* the first column whose centre is east of the west edge of ground cell ix */
static int32_t first_col_east_of(const Topdown *t, int32_t ix) {
    return first_cell_past((float)ix * GROUND_CELL_M * t->frame.cpm - t->frame.origin_col);
}

/* the first row whose centre is south of the south edge of ground cell iy */
static int32_t first_row_south_of(const Topdown *t, int32_t iy) {
    return first_cell_past(-(float)iy * GROUND_CELL_M * t->frame.rpm - t->frame.origin_row);
}

/* the ground point at the centre of a cell, before the terrain lifts it */
static Vec2 topdown_pos(const Topdown *t, int32_t col, int32_t row) {
    return (Vec2){ (t->frame.origin_col + (float)col + 0.5f) * t->m_per_col,
                   -(t->frame.origin_row + (float)row + 0.5f) * t->m_per_row };
}

/* where the view draws that ground point: up the screen by the terrain height */
static CellPos lifted(const Topdown *t, CellPos at) {
    Vec2 pos = topdown_pos(t, at.col, at.row);
    float lift_rows = terrain_height(t->terrain, pos.x, pos.y) * t->frame.rise_rpm;
    return (CellPos){ at.col, ground_floor((float)at.row - lift_rows) };
}

static void draw_stain_side(const Side *s) {
    for (int32_t col = 0; col < s->out->cols; col++) {
        float x = side_x(s, col);
        float stain = stain_at(s, (Vec2){ x, s->frame.slice_y_m });
        if (stain > 0.0f) {
            grid_put(s->out, (CellPos){ col, side_surface_row(s, x) }, stain_cell(stain));
        }
    }
}

static void draw_ticks_side(const Side *s) {
    const GroundRect awake = s->awake;
    const Cell tick = cell_of('|', LATTICE_COLOUR);
    const int32_t slice_iy = ground_floor(s->frame.slice_y_m * GROUND_CELLS_PER_M);
    if (slice_iy < awake.iy0 || slice_iy >= awake.iy1) {
        return;
    }
    for (int32_t ix = awake.ix0; ix <= awake.ix1; ix += GROUND_TILE_CELLS) {
        int32_t col =
            first_cell_past((float)ix * GROUND_CELL_M * s->frame.cpm - s->frame.origin_col);
        int32_t surface_row = side_surface_row(s, side_x(s, col));
        for (int32_t depth = 1; depth <= SIDE_TICK_ROWS; depth++) {
            grid_put(s->out, (CellPos){ col, surface_row + depth }, tick);
        }
        const GroundTileNote *note = fresh_note_at(s->debug, (GroundCell){ ix, slice_iy });
        if (note) {
            draw_label(s->out, (CellPos){ col + 1, surface_row + SIDE_TICK_ROWS }, note->slept_s);
        }
    }
}

static float side_x(const Side *s, int32_t col) {
    return (s->frame.origin_col + (float)col + 0.5f) / s->frame.cpm;
}

static int32_t side_surface_row(const Side *s, float x) {
    float height_m = terrain_height(s->terrain, x, s->frame.slice_y_m);
    return s->frame.horizon_row - ground_floor(height_m * s->frame.rpm);
}

/* 0 where the ground is asleep or not stored */
static float stain_at(const Side *s, Vec2 pos) {
    GroundCell cell = ground_cell_of(pos);
    if (!ground_rect_contains(s->awake, cell)) {
        return 0.0f;
    }
    return s->debug->stain[ground_index(s->debug->grid, cell.ix, cell.iy)];
}

/* the note of the tile holding cell while its sleep label is due, else NULL */
static const GroundTileNote *fresh_note_at(const GroundDebug *debug, GroundCell cell) {
    if (!ground_contains(debug->grid, cell.ix, cell.iy)) {
        return NULL;
    }
    const GroundTileNote *note = &debug->notes[ground_tile_index(debug->grid, cell.ix, cell.iy)];
    bool fresh = debug->grid->calendar_s - note->woke_at_s < (double)GROUND_SLEEP_LABEL_S;
    return note->slept_s > 0.0f && fresh ? note : NULL;
}

static void draw_label(Grid *out, CellPos at, float slept_s) {
    char text[LABEL_CHARS];
    snprintf(text, sizeof text, "slept %.1fs", (double)slept_s);
    grid_text(out, at, text, LABEL_COLOUR);
}

static Cell stain_cell(float stain) {
    const int32_t levels = (int32_t)sizeof STAIN_RAMP - 1;
    int32_t level = clamp_i32((int32_t)(stain * (float)levels), 0, levels - 1);
    float brightness = STAIN_MIN_BRIGHTNESS + (1.0f - STAIN_MIN_BRIGHTNESS) * stain;
    Rgb colour = { (uint8_t)((float)STAIN_COLOUR.r * brightness),
                   (uint8_t)((float)STAIN_COLOUR.g * brightness),
                   (uint8_t)((float)STAIN_COLOUR.b * brightness) };
    return cell_of(STAIN_RAMP[level], colour);
}

/* first or the cell after it, whichever is an even cell of the world: the dots of an edge stay on
 * the ground when the screen scrolls (origin is the screen's first cell, a whole number) */
static int32_t first_dot(int32_t first, float origin) {
    return first + (int32_t)((uint32_t)(first + ground_floor(origin)) % EDGE_DOT_CELLS);
}

/* the first cell whose centre is at or past edge (cells are 1 wide, centres at + 0.5):
 * ceil(edge - 0.5), written with the inline floor */
static int32_t first_cell_past(float edge) {
    return -ground_floor(0.5f - edge);
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
