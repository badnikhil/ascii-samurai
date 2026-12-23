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
static void catch_up_tiles(GroundGrid *grid, GroundRect rect, double until_s);
static TileRect stored_tiles_of(const GroundGrid *grid, GroundRect rect);
static void catch_up_tile(const GroundGrid *grid, int32_t tx, int32_t ty, float elapsed_s);
static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count);

bool ground_init(GroundGrid *grid, GroundRect extent) {
    *grid = (GroundGrid){ 0 };
    if (!extent_is_valid(extent)) {
        fprintf(stderr,
                "ground: extent x %d..%d y %d..%d must be non-empty, tile aligned (%d cells), at "
                "most %d cells along an axis and %d in all\n",
                extent.ix0, extent.ix1, extent.iy0, extent.iy1, GROUND_TILE_CELLS,
                GROUND_MAX_AXIS_CELLS, INT32_MAX);
        return false;
    }
    grid->origin_ix = extent.ix0;
    grid->origin_iy = extent.iy0;
    grid->cols = extent.ix1 - extent.ix0;
    grid->rows = extent.iy1 - extent.iy0;
    grid->tile_cols = grid->cols / GROUND_TILE_CELLS;
    grid->tile_rows = grid->rows / GROUND_TILE_CELLS;
    size_t tile_count = (size_t)grid->tile_cols * (size_t)grid->tile_rows;
    grid->tile_current_at_s = calloc(tile_count, sizeof *grid->tile_current_at_s);
    if (!grid->tile_current_at_s) {
        fprintf(stderr, "ground: cannot allocate the clocks of %zu tiles\n", tile_count);
        return false;
    }
    return true;
}

void ground_shutdown(GroundGrid *grid) {
    free(grid->tile_current_at_s);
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
    catch_up_tiles(grid, grid->active, step_start_s);
}

GroundRect ground_active_rect(Vec2 focus) {
    int32_t centre_tx = ground_floor(focus.x * GROUND_TILES_PER_M + 0.5f); /* nearest tile corner */
    int32_t centre_ty = ground_floor(focus.y * GROUND_TILES_PER_M + 0.5f);
    int32_t ix0 = (centre_tx - GROUND_ACTIVE_TILES_X / 2) * GROUND_TILE_CELLS;
    int32_t iy0 = (centre_ty - GROUND_ACTIVE_TILES_Y / 2) * GROUND_TILE_CELLS;
    return (GroundRect){ ix0, iy0, ix0 + GROUND_ACTIVE_COLS, iy0 + GROUND_ACTIVE_ROWS };
}

GroundRect ground_prepare_write(GroundGrid *grid, GroundRect rect) {
    catch_up_tiles(grid, rect, grid->calendar_s);
    return ground_clip(grid, rect);
}

GroundRect ground_clip(const GroundGrid *grid, GroundRect rect) {
    const GroundRect all = ground_bounds(grid);
    const GroundRect stored = {
        rect.ix0 > all.ix0 ? rect.ix0 : all.ix0,
        rect.iy0 > all.iy0 ? rect.iy0 : all.iy0,
        rect.ix1 < all.ix1 ? rect.ix1 : all.ix1,
        rect.iy1 < all.iy1 ? rect.iy1 : all.iy1,
    };
    if (stored.ix0 >= stored.ix1 || stored.iy0 >= stored.iy1) {
        return (GroundRect){ all.ix0, all.iy0, all.ix0, all.iy0 };
    }
    return stored;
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
    return hash_bytes(hash, grid->tile_current_at_s, tile_count * sizeof *grid->tile_current_at_s);
}

static bool extent_is_valid(GroundRect extent) {
    int64_t cols = (int64_t)extent.ix1 - extent.ix0, rows = (int64_t)extent.iy1 - extent.iy0;
    bool aligned = extent.ix0 % GROUND_TILE_CELLS == 0 && extent.iy0 % GROUND_TILE_CELLS == 0 &&
                   cols % GROUND_TILE_CELLS == 0 && rows % GROUND_TILE_CELLS == 0;
    bool fits =
        cols <= GROUND_MAX_AXIS_CELLS && rows <= GROUND_MAX_AXIS_CELLS && cols * rows <= INT32_MAX;
    return aligned && cols > 0 && rows > 0 && fits;
}

/* brings the tiles that rect touches from their own time up to until_s; from here on they count as
 * current for the whole step, which ends at calendar_s */
static void catch_up_tiles(GroundGrid *grid, GroundRect rect, double until_s) {
    const TileRect tiles = stored_tiles_of(grid, rect);
    for (int32_t ty = tiles.ty0; ty < tiles.ty1; ty++) {
        double *row_current_at_s = grid->tile_current_at_s + ty * grid->tile_cols;
        for (int32_t tx = tiles.tx0; tx < tiles.tx1; tx++) {
            double elapsed_s = until_s - row_current_at_s[tx];
            if (elapsed_s > 0.0) {
                catch_up_tile(grid, tx, ty, (float)elapsed_s);
            }
            row_current_at_s[tx] = grid->calendar_s;
        }
    }
}

/* every stored tile that rect touches */
static TileRect stored_tiles_of(const GroundGrid *grid, GroundRect rect) {
    const GroundRect stored = ground_clip(grid, rect);
    const int32_t round_up = GROUND_TILE_CELLS - 1;
    return (TileRect){ (stored.ix0 - grid->origin_ix) / GROUND_TILE_CELLS,
                       (stored.iy0 - grid->origin_iy) / GROUND_TILE_CELLS,
                       (stored.ix1 - grid->origin_ix + round_up) / GROUND_TILE_CELLS,
                       (stored.iy1 - grid->origin_iy + round_up) / GROUND_TILE_CELLS };
}

static void catch_up_tile(const GroundGrid *grid, int32_t tx, int32_t ty, float elapsed_s) {
    int32_t ix0 = grid->origin_ix + tx * GROUND_TILE_CELLS;
    int32_t iy0 = grid->origin_iy + ty * GROUND_TILE_CELLS;
    const GroundRect tile_rect = { ix0, iy0, ix0 + GROUND_TILE_CELLS, iy0 + GROUND_TILE_CELLS };
    for (int32_t i = 0; i < grid->layer_count; i++) {
        grid->layers[i].catch_up(grid->layers[i].state, tile_rect, elapsed_s);
    }
}

static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count) {
    const uint8_t *byte = bytes;
    for (size_t i = 0; i < count; i++) {
        hash = (hash ^ byte[i]) * FNV_PRIME;
    }
    return hash;
}
