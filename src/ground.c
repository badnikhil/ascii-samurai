#include "ground.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FNV_OFFSET 2166136261u
#define FNV_PRIME 16777619u

typedef struct {
    int32_t tx0, ty0, tx1, ty1;
} TileRect; /* tile indices into the grid's own tile array, half-open */

static bool extent_is_valid(GroundRect extent);
static TileRect stored_tiles_of(const GroundGrid *grid, GroundRect rect);
static void catch_up_tile(const GroundGrid *grid, int32_t tx, int32_t ty, float asleep_s);
static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count);

bool ground_init(GroundGrid *grid, GroundRect extent) {
    *grid = (GroundGrid){ 0 };
    if (!extent_is_valid(extent)) {
        fprintf(stderr,
                "ground: extent x %d..%d y %d..%d must be non-empty, tile aligned (%d cells) and "
                "hold at most %d cells\n",
                extent.ix0, extent.ix1, extent.iy0, extent.iy1, GROUND_TILE_CELLS, INT32_MAX);
        return false;
    }
    grid->origin_ix = extent.ix0;
    grid->origin_iy = extent.iy0;
    grid->cols = extent.ix1 - extent.ix0;
    grid->rows = extent.iy1 - extent.iy0;
    grid->tile_cols = grid->cols / GROUND_TILE_CELLS;
    grid->tile_rows = grid->rows / GROUND_TILE_CELLS;
    size_t tile_count = (size_t)grid->tile_cols * (size_t)grid->tile_rows;
    grid->tile_last_active_s = calloc(tile_count, sizeof *grid->tile_last_active_s);
    if (!grid->tile_last_active_s) {
        fprintf(stderr, "ground: cannot allocate the clocks of %zu tiles\n", tile_count);
        return false;
    }
    return true;
}

void ground_shutdown(GroundGrid *grid) {
    free(grid->tile_last_active_s);
    *grid = (GroundGrid){ 0 };
}

bool ground_layer_register(GroundGrid *grid, GroundLayer layer) {
    if (grid->layer_count >= GROUND_MAX_LAYERS || !layer.catch_up) {
        fprintf(stderr, "ground: cannot register layer %s (%d of %d used, catch_up %s)\n",
                layer.name, grid->layer_count, GROUND_MAX_LAYERS,
                layer.catch_up ? "given" : "missing");
        return false;
    }
    grid->layers[grid->layer_count++] = layer;
    return true;
}

/* ponytail: no dead band, so a focus that hovers on a tile edge re-wakes one line of tiles per
 * crossing; add one if the HUD ever shows catch-up spikes while standing still. */
void ground_step(GroundGrid *grid, Vec2 focus, float calendar_dt_s) {
    /* this step's systems integrate from here on, so a woken tile is owed the time up to here */
    const double step_start_s = grid->calendar_s;
    grid->calendar_s += (double)calendar_dt_s;
    grid->active = ground_active_rect(focus);
    const TileRect tiles = stored_tiles_of(grid, grid->active);
    for (int32_t ty = tiles.ty0; ty < tiles.ty1; ty++) {
        double *row_last_active_s = grid->tile_last_active_s + ty * grid->tile_cols;
        for (int32_t tx = tiles.tx0; tx < tiles.tx1; tx++) {
            double asleep_s = step_start_s - row_last_active_s[tx];
            if (asleep_s > 0.0) {
                catch_up_tile(grid, tx, ty, (float)asleep_s);
            }
            row_last_active_s[tx] = grid->calendar_s;
        }
    }
}

GroundRect ground_active_rect(Vec2 focus) {
    int32_t centre_tx = ground_floor(focus.x * GROUND_TILES_PER_M + 0.5f); /* nearest tile corner */
    int32_t centre_ty = ground_floor(focus.y * GROUND_TILES_PER_M + 0.5f);
    int32_t ix0 = (centre_tx - GROUND_ACTIVE_TILES_X / 2) * GROUND_TILE_CELLS;
    int32_t iy0 = (centre_ty - GROUND_ACTIVE_TILES_Y / 2) * GROUND_TILE_CELLS;
    return (GroundRect){ ix0, iy0, ix0 + GROUND_ACTIVE_COLS, iy0 + GROUND_ACTIVE_ROWS };
}

/* ponytail: the storage is one plain block, so the answer is one span; a streamed (wrapping)
 * window would split the rect at its seams here, up to GROUND_MAX_SPANS, and no caller changes. */
GroundSpans ground_spans(const GroundGrid *grid, GroundRect rect) {
    GroundSpans spans = { 0 };
    const GroundRect stored = ground_rect_intersect(rect, ground_bounds(grid));
    if (!ground_rect_is_empty(stored)) {
        spans.span[spans.count++] = (GroundSpan){
            .first_index = ground_index(grid, stored.ix0, stored.iy0),
            .stride = grid->cols,
            .cols = stored.ix1 - stored.ix0,
            .rows = stored.iy1 - stored.iy0,
            .ix0 = stored.ix0,
            .iy0 = stored.iy0,
        };
    }
    return spans;
}

/* PERF: memset instead of calloc so no page of a field is first touched (and faulted in) inside
 * the frame loop. */
void *ground_field_alloc(const GroundGrid *grid, size_t bytes_per_cell) {
    size_t bytes = (size_t)grid->cols * (size_t)grid->rows * bytes_per_cell;
    void *field = NULL;
    if (posix_memalign(&field, GROUND_FIELD_ALIGN_BYTES, bytes) != 0) {
        fprintf(stderr, "ground: cannot allocate a field of %zu bytes\n", bytes);
        return NULL;
    }
    memset(field, 0, bytes);
    return field;
}

void ground_field_free(void *field) {
    free(field);
}

/* ponytail: walks every tile clock, about 1 ns per byte (0.4 ms for a 1 km island); keep a
 * running hash in ground_step if something wants it every frame. */
uint32_t ground_hash(const GroundGrid *grid) {
    size_t tile_count = (size_t)grid->tile_cols * (size_t)grid->tile_rows;
    uint32_t hash = hash_bytes(FNV_OFFSET, &grid->active, sizeof grid->active);
    hash = hash_bytes(hash, &grid->calendar_s, sizeof grid->calendar_s);
    return hash_bytes(hash, grid->tile_last_active_s,
                      tile_count * sizeof *grid->tile_last_active_s);
}

static bool extent_is_valid(GroundRect extent) {
    int64_t cols = (int64_t)extent.ix1 - extent.ix0, rows = (int64_t)extent.iy1 - extent.iy0;
    bool aligned = extent.ix0 % GROUND_TILE_CELLS == 0 && extent.iy0 % GROUND_TILE_CELLS == 0 &&
                   cols % GROUND_TILE_CELLS == 0 && rows % GROUND_TILE_CELLS == 0;
    return aligned && cols > 0 && rows > 0 && cols * rows <= INT32_MAX;
}

/* rect and the grid are both tile aligned, so the divisions are exact */
static TileRect stored_tiles_of(const GroundGrid *grid, GroundRect rect) {
    const GroundRect stored = ground_rect_intersect(rect, ground_bounds(grid));
    if (ground_rect_is_empty(stored)) {
        return (TileRect){ 0, 0, 0, 0 };
    }
    return (TileRect){ (stored.ix0 - grid->origin_ix) / GROUND_TILE_CELLS,
                       (stored.iy0 - grid->origin_iy) / GROUND_TILE_CELLS,
                       (stored.ix1 - grid->origin_ix) / GROUND_TILE_CELLS,
                       (stored.iy1 - grid->origin_iy) / GROUND_TILE_CELLS };
}

static void catch_up_tile(const GroundGrid *grid, int32_t tx, int32_t ty, float asleep_s) {
    int32_t ix0 = grid->origin_ix + tx * GROUND_TILE_CELLS;
    int32_t iy0 = grid->origin_iy + ty * GROUND_TILE_CELLS;
    const GroundRect tile_rect = { ix0, iy0, ix0 + GROUND_TILE_CELLS, iy0 + GROUND_TILE_CELLS };
    for (int32_t i = 0; i < grid->layer_count; i++) {
        grid->layers[i].catch_up(grid->layers[i].state, tile_rect, asleep_s);
    }
}

static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count) {
    const uint8_t *byte = bytes;
    for (size_t i = 0; i < count; i++) {
        hash = (hash ^ byte[i]) * FNV_PRIME;
    }
    return hash;
}
