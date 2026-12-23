/* ground: the 0.25 m world-space grid that every ground system (grass, surface water, soil, snow,
 * fire, litter) stores its fields on. It owns the addressing (world cell <-> storage index), the
 * active rectangle around the focus, the per-tile dormancy clock and the catch-up callbacks. It
 * owns no field: a field is one flat array per quantity, cols * rows cells, row-major with the
 * south-west cell first, allocated by its system with ground_field_alloc.
 *
 * World cell (ix, iy) covers [ix, ix + 1) x [iy, iy + 1) * GROUND_CELL_M, so its centre is at
 * ((ix + 0.5) * GROUND_CELL_M, (iy + 0.5) * GROUND_CELL_M). ground_index is the only place that
 * turns a world cell into a storage index.
 *
 * A system walks a rectangle like this (clipped once, no bounds test per cell):
 *
 *     GroundSpans spans = ground_spans(grid, grid->active);
 *     for (int32_t s = 0; s < spans.count; s++) {
 *         for (int32_t row = 0; row < spans.span[s].rows; row++) {
 *             step_row(field + ground_span_row(spans.span[s], row), spans.span[s].cols);
 *         }
 *     }
 *
 * PERF: the grid and the active rect are tile aligned, so such a row is a whole number of tiles.
 * Walk it GROUND_TILE_CELLS at a time with a constant inner trip count:
 *
 *     for (int32_t first = 0; first < cols; first += GROUND_TILE_CELLS) {
 *         for (int32_t i = first; i < first + GROUND_TILE_CELLS; i++) { cell[i] *= decay; }
 *     }
 *
 * gcc -O2 vectorises that and leaves a loop over `cols` scalar: 0.50 -> 0.13 ns per cell for a
 * float read-modify-write, 0.72 -> 0.18 for a sum kept in GROUND_TILE_CELLS lanes (make bench,
 * "ground relax" and "ground sum" lines). A rect that is not tile aligned (a body's box) takes
 * the plain loop.
 *
 * Inside a span the east neighbour is index + 1 and the north neighbour is index + stride; a
 * stencil must not step over a span's edge that way. Everything a loop needs per cell or per
 * sample is `static inline` below (no cross-file call per cell). */
#ifndef GROUND_H
#define GROUND_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

#define GROUND_CELL_M 0.25f
#define GROUND_CELLS_PER_M 4.0f /* exact, so a position is scaled by a multiply */
#define GROUND_TILE_M 4.0f      /* GROUND_TILE_CELLS * GROUND_CELL_M */
#define GROUND_TILES_PER_M 0.25f

enum {
    GROUND_TILE_CELLS = 16,     /* a tile is the unit of sleeping and waking */
    GROUND_ACTIVE_TILES_X = 16, /* the active rect: 64 m east-west ... */
    GROUND_ACTIVE_TILES_Y = 12, /* ... by 48 m north-south */
    GROUND_ACTIVE_COLS = GROUND_ACTIVE_TILES_X * GROUND_TILE_CELLS,
    GROUND_ACTIVE_ROWS = GROUND_ACTIVE_TILES_Y * GROUND_TILE_CELLS,
    GROUND_MAX_LAYERS = 24,
    GROUND_MAX_SPANS = 4,         /* a rect that wraps a toroidal window in x and in y */
    GROUND_FIELD_ALIGN_BYTES = 64 /* a cache line */
};

typedef struct {
    int32_t ix, iy;
} GroundCell; /* a world cell */

typedef struct {
    int32_t ix0, iy0, ix1, iy1;
} GroundRect; /* world cells, half-open: [ix0, ix1) x [iy0, iy1) */

typedef struct {
    int32_t first_index; /* storage index of the span's south-west cell */
    int32_t stride;      /* storage distance from a cell to its north neighbour */
    int32_t cols, rows;
    int32_t ix0, iy0; /* the world cell at first_index */
} GroundSpan;         /* a block of a rect whose rows are contiguous in storage */

typedef struct {
    int32_t count;
    GroundSpan span[GROUND_MAX_SPANS];
} GroundSpans;

/* Applies a layer's closed-form long-time solution to one tile that slept for
 * elapsed_calendar_s (> 0). Called once per woken tile, never per cell. */
typedef void (*GroundCatchUpFn)(void *state, GroundRect tile_rect, float elapsed_calendar_s);

typedef struct {
    const char *name; /* a string literal */
    void *state;      /* borrowed for the grid's lifetime; handed back to catch_up */
    GroundCatchUpFn catch_up;
} GroundLayer;

typedef struct {
    int32_t origin_ix, origin_iy; /* the world cell at storage index 0 */
    int32_t cols, rows;           /* multiples of GROUND_TILE_CELLS */
    GroundRect active;            /* set by ground_step; may overhang the grid */
    double calendar_s;            /* calendar time accumulated by ground_step */
    int32_t tile_cols, tile_rows; /* cols, rows / GROUND_TILE_CELLS */
    double *tile_last_active_s;   /* owned, one per tile: calendar_s after its last active step */
    GroundLayer layers[GROUND_MAX_LAYERS];
    int32_t layer_count;
} GroundGrid;

typedef struct {
    int32_t sw, se, nw, ne; /* storage indices of the four cells whose centres surround a point */
    float east, north;      /* 0..1: how far the point is toward the east and the north cells */
} GroundTaps;

typedef struct {
    float sw, se, nw, ne;
} GroundCorners;

/* extent: the world cells the grid stores; non-empty, each edge a multiple of GROUND_TILE_CELLS */
MUST_CHECK bool ground_init(GroundGrid *grid, GroundRect extent);
void ground_shutdown(GroundGrid *grid);
/* false when GROUND_MAX_LAYERS are registered already or the layer has no catch_up */
MUST_CHECK bool ground_layer_register(GroundGrid *grid, GroundLayer layer);
/* Moves the active rect to the focus, lets every layer catch up each tile that wakes, and
 * advances the calendar by calendar_dt_s. Call it before the ground systems of the same step. */
void ground_step(GroundGrid *grid, Vec2 focus, float calendar_dt_s);
/* always GROUND_ACTIVE_COLS x GROUND_ACTIVE_ROWS, tile aligned, the focus within 2 m of its centre
 */
GroundRect ground_active_rect(Vec2 focus);
/* the part of rect that the grid stores, as blocks; count 0 when they do not overlap */
GroundSpans ground_spans(const GroundGrid *grid, GroundRect rect);
/* cols * rows cells of bytes_per_cell, zeroed, cache-line aligned, every page touched; NULL (and a
 * message) when out of memory. Release with ground_field_free. */
MUST_CHECK void *ground_field_alloc(const GroundGrid *grid, size_t bytes_per_cell);
void ground_field_free(void *field);
uint32_t ground_hash(const GroundGrid *grid); /* the active rect, the calendar, every tile clock */

/* PERF: floorf is a libm call per sample without SSE4.1; this is a convert and a compare inline:
 * ground_cell_of 2.0 -> 0.58 ns (make bench, "ground_cell_of" and "the same with floorf").
 * |v| must be below 2^31. */
static inline int32_t ground_floor(float v) {
    int32_t truncated = (int32_t)v;
    return truncated - (v < (float)truncated);
}

/* v limited to [0, last]; NaN gives 0, so a sampler never leaves the grid */
static inline float ground_clamp(float v, float last) {
    float not_below = v > 0.0f ? v : 0.0f;
    return not_below < last ? not_below : last;
}

static inline GroundCell ground_cell_of(Vec2 pos) {
    return (GroundCell){ ground_floor(pos.x * GROUND_CELLS_PER_M),
                         ground_floor(pos.y * GROUND_CELLS_PER_M) };
}

static inline Vec2 ground_cell_centre(GroundCell cell) {
    return (Vec2){ ((float)cell.ix + 0.5f) * GROUND_CELL_M,
                   ((float)cell.iy + 0.5f) * GROUND_CELL_M };
}

static inline bool ground_contains(const GroundGrid *grid, int32_t ix, int32_t iy) {
    int32_t col = ix - grid->origin_ix, row = iy - grid->origin_iy;
    return col >= 0 && row >= 0 && col < grid->cols && row < grid->rows;
}

/* (ix, iy) must be on the grid: check with ground_contains, or clip a rect with ground_spans */
static inline int32_t ground_index(const GroundGrid *grid, int32_t ix, int32_t iy) {
    return (ix - grid->origin_ix) + (iy - grid->origin_iy) * grid->cols;
}

/* the cell under pos, or the nearest edge cell when pos is off the grid: for discrete fields */
static inline int32_t ground_index_at(const GroundGrid *grid, Vec2 pos) {
    float col = pos.x * GROUND_CELLS_PER_M - (float)grid->origin_ix;
    float row = pos.y * GROUND_CELLS_PER_M - (float)grid->origin_iy;
    int32_t ix = grid->origin_ix + (int32_t)ground_clamp(col, (float)(grid->cols - 1));
    int32_t iy = grid->origin_iy + (int32_t)ground_clamp(row, (float)(grid->rows - 1));
    return ground_index(grid, ix, iy);
}

/* The bilinear set-up for pos, shared by every field sampled there. Values live at cell centres;
 * beyond the outermost centres the edge value continues (clamp to edge). */
static inline GroundTaps ground_taps(const GroundGrid *grid, Vec2 pos) {
    float col = pos.x * GROUND_CELLS_PER_M - 0.5f - (float)grid->origin_ix;
    float row = pos.y * GROUND_CELLS_PER_M - 0.5f - (float)grid->origin_iy;
    col = ground_clamp(col, (float)(grid->cols - 1));
    row = ground_clamp(row, (float)(grid->rows - 1));
    int32_t west = (int32_t)col < grid->cols - 2 ? (int32_t)col : grid->cols - 2;
    int32_t south = (int32_t)row < grid->rows - 2 ? (int32_t)row : grid->rows - 2;
    int32_t ix = grid->origin_ix + west, iy = grid->origin_iy + south;
    return (GroundTaps){ ground_index(grid, ix, iy),
                         ground_index(grid, ix + 1, iy),
                         ground_index(grid, ix, iy + 1),
                         ground_index(grid, ix + 1, iy + 1),
                         col - (float)west,
                         row - (float)south };
}

static inline float ground_blend(GroundCorners value, GroundTaps taps) {
    float south = lerpf(value.sw, value.se, taps.east);
    float north = lerpf(value.nw, value.ne, taps.east);
    return lerpf(south, north, taps.north);
}

static inline float ground_sample_f32(const float *field, GroundTaps taps) {
    GroundCorners value = { field[taps.sw], field[taps.se], field[taps.nw], field[taps.ne] };
    return ground_blend(value, taps);
}

static inline float ground_sample_u8(const uint8_t *field, GroundTaps taps) {
    GroundCorners value = { field[taps.sw], field[taps.se], field[taps.nw], field[taps.ne] };
    return ground_blend(value, taps);
}

static inline float ground_sample_i8(const int8_t *field, GroundTaps taps) {
    GroundCorners value = { field[taps.sw], field[taps.se], field[taps.nw], field[taps.ne] };
    return ground_blend(value, taps);
}

static inline GroundRect ground_bounds(const GroundGrid *grid) {
    return (GroundRect){ grid->origin_ix, grid->origin_iy, grid->origin_ix + grid->cols,
                         grid->origin_iy + grid->rows };
}

static inline bool ground_rect_is_empty(GroundRect rect) {
    return rect.ix1 <= rect.ix0 || rect.iy1 <= rect.iy0;
}

static inline GroundRect ground_rect_intersect(GroundRect a, GroundRect b) {
    return (GroundRect){ a.ix0 > b.ix0 ? a.ix0 : b.ix0, a.iy0 > b.iy0 ? a.iy0 : b.iy0,
                         a.ix1 < b.ix1 ? a.ix1 : b.ix1, a.iy1 < b.iy1 ? a.iy1 : b.iy1 };
}

/* every cell that the box from min to max (metres, min <= max) touches */
static inline GroundRect ground_rect_covering(Vec2 min, Vec2 max) {
    GroundCell first = ground_cell_of(min), last = ground_cell_of(max);
    return (GroundRect){ first.ix, first.iy, last.ix + 1, last.iy + 1 };
}

static inline bool ground_rect_contains(GroundRect rect, GroundCell cell) {
    return cell.ix >= rect.ix0 && cell.ix < rect.ix1 && cell.iy >= rect.iy0 && cell.iy < rect.iy1;
}

/* index of the tile holding a stored cell, for per-tile data: 0 .. tile_cols * tile_rows - 1 */
static inline int32_t ground_tile_index(const GroundGrid *grid, int32_t ix, int32_t iy) {
    int32_t tx = (ix - grid->origin_ix) / GROUND_TILE_CELLS;
    int32_t ty = (iy - grid->origin_iy) / GROUND_TILE_CELLS;
    return tx + ty * grid->tile_cols;
}

/* storage index of the first (west) cell of a span's row; rows count from the south */
static inline int32_t ground_span_row(GroundSpan span, int32_t row) {
    return span.first_index + row * span.stride;
}
#endif
