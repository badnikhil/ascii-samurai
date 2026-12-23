#include "ground.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"

/* A tile this little behind is current. A day number in double resolves nanoseconds, and the float
 * step of the clock is up to 4 ms off its double sum at the largest time scales. */
#define CURRENT_WITHIN_S 0.01

typedef struct {
    int32_t tx0, ty0, tx1, ty1;
} TileRect; /* tile indices into the grid's own tile array, half-open */

static bool extent_is_valid(GroundRect extent);
static void pull_back_tile_clocks(GroundGrid *grid, double to_day);
static void catch_up_tiles(GroundGrid *grid, GroundRect rect, double until_day);
static TileRect stored_tiles_of(const GroundGrid *grid, GroundRect rect);
static void catch_up_tile(const GroundGrid *grid, int32_t tx, int32_t ty, float elapsed_s);

bool ground_init(GroundGrid *grid, GroundRect extent, const SimClock *clock) {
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
    grid->tile_current_day = malloc(tile_count * sizeof *grid->tile_current_day);
    if (!grid->tile_current_day) {
        fprintf(stderr, "ground: cannot allocate the clocks of %zu tiles\n", tile_count);
        return false;
    }
    grid->calendar_day = clock_calendar_day(clock);
    for (size_t tile = 0; tile < tile_count; tile++) {
        grid->tile_current_day[tile] = grid->calendar_day;
    }
    return true;
}

void ground_shutdown(GroundGrid *grid) {
    free(grid->tile_current_day);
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
void ground_step(GroundGrid *grid, Vec2 focus, const SimClock *clock) {
    const double last_day = grid->calendar_day;
    grid->calendar_day = clock_calendar_day(clock);
    grid->active = ground_active_rect(focus);
    /* this step's systems integrate the step itself, so a tile is owed the time up to its start */
    const double step_days = (double)clock_calendar_dt_s(clock) / CLOCK_DAY_S;
    const double start_day = grid->calendar_day - step_days;
    if (grid->calendar_day < last_day) {
        pull_back_tile_clocks(grid, start_day);
    }
    catch_up_tiles(grid, grid->active, start_day);
}

GroundRect ground_active_rect(Vec2 focus) {
    int32_t centre_tx = floor_to_i32(focus.x * GROUND_TILES_PER_M + 0.5f); /* nearest tile corner */
    int32_t centre_ty = floor_to_i32(focus.y * GROUND_TILES_PER_M + 0.5f);
    int32_t ix0 = (centre_tx - GROUND_ACTIVE_TILES_X / 2) * GROUND_TILE_CELLS;
    int32_t iy0 = (centre_ty - GROUND_ACTIVE_TILES_Y / 2) * GROUND_TILE_CELLS;
    return (GroundRect){ ix0, iy0, ix0 + GROUND_ACTIVE_COLS, iy0 + GROUND_ACTIVE_ROWS };
}

GroundRect ground_prepare_write(GroundGrid *grid, GroundRect rect) {
    catch_up_tiles(grid, rect, grid->calendar_day);
    return ground_clip(grid, rect);
}

GroundRect ground_clip(const GroundGrid *grid, GroundRect rect) {
    const GroundRect all = ground_bounds(grid);
    const GroundRect stored = ground_rect_intersect(rect, all);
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
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &grid->active, sizeof grid->active);
    hash = fnv1a_bytes(hash, &grid->calendar_day, sizeof grid->calendar_day);
    return fnv1a_bytes(hash, grid->tile_current_day, tile_count * sizeof *grid->tile_current_day);
}

static bool extent_is_valid(GroundRect extent) {
    int64_t cols = (int64_t)extent.ix1 - extent.ix0, rows = (int64_t)extent.iy1 - extent.iy0;
    bool aligned = extent.ix0 % GROUND_TILE_CELLS == 0 && extent.iy0 % GROUND_TILE_CELLS == 0 &&
                   cols % GROUND_TILE_CELLS == 0 && rows % GROUND_TILE_CELLS == 0;
    bool fits =
        cols <= GROUND_MAX_AXIS_CELLS && rows <= GROUND_MAX_AXIS_CELLS && cols * rows <= INT32_MAX;
    return aligned && cols > 0 && rows > 0 && fits;
}

/* The calendar was set back: no tile may stand in the future, or the time from here on would go
 * uncounted until the calendar has passed its stamp again. */
static void pull_back_tile_clocks(GroundGrid *grid, double to_day) {
    for (int32_t tile = 0; tile < grid->tile_cols * grid->tile_rows; tile++) {
        if (grid->tile_current_day[tile] > to_day) {
            grid->tile_current_day[tile] = to_day;
        }
    }
}

/* brings the tiles that rect touches from their own time up to until_day; from here on they count
 * as current for the whole step, which ends at calendar_day */
static void catch_up_tiles(GroundGrid *grid, GroundRect rect, double until_day) {
    const TileRect tiles = stored_tiles_of(grid, rect);
    for (int32_t ty = tiles.ty0; ty < tiles.ty1; ty++) {
        double *row_current_day = grid->tile_current_day + ty * grid->tile_cols;
        for (int32_t tx = tiles.tx0; tx < tiles.tx1; tx++) {
            double elapsed_s = (until_day - row_current_day[tx]) * CLOCK_DAY_S;
            if (elapsed_s > CURRENT_WITHIN_S) {
                catch_up_tile(grid, tx, ty, (float)elapsed_s);
            }
            row_current_day[tx] = grid->calendar_day;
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
