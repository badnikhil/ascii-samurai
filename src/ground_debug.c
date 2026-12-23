#include "ground_debug.h"

#include <math.h>

#define SIDE_TICK_ROWS 2 /* a tile edge is a tick this many rows deep under the surface */
#define STAIN_MIN_BRIGHTNESS 0.35f

static const Rgb EDGE_COLOUR = { 110, 190, 210 };
static const Rgb STAIN_COLOUR = { 235, 170, 60 };
static const char STAIN_RAMP[] = ".:-=+*#%@";

typedef struct { /* what a draw call reads and writes */
    const GroundDebug *debug;
    const Terrain *terrain;
    const ViewFrame *frame;
    Grid *world;
    GroundRect awake; /* the stored part of the active rect */
} Canvas;

static void catch_up_stain(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void fade_rect(GroundDebug *debug, GroundRect rect, float keep);
static void fade_row(float *restrict cell, int32_t cols, float keep);
static GroundRect shown_rect(const Canvas *c);
static void draw_stain_topdown(const Canvas *c, GroundRect shown);
static void draw_stain_cell(const Canvas *c, GroundCell ground, float stain);
static void draw_edges_topdown(const Canvas *c, GroundRect shown);
static void draw_edge_dot(const Canvas *c, GroundCell corner, char glyph);
static void draw_stain_side(const Canvas *c);
static void draw_ticks_side(const Canvas *c);
static float stain_at(const Canvas *c, Vec2 pos);
static ScreenPos project_ground(const Canvas *c, Vec2 pos);
static void paint_ground(Grid *world, CellPos at, float depth_m, Cell cell);
static Cell stain_cell(float stain);
static int32_t first_cell_past(float edge);

bool ground_debug_init(GroundDebug *debug, GroundGrid *grid) {
    *debug = (GroundDebug){ .grid = grid };
    debug->stain = ground_field_alloc(grid, sizeof *debug->stain);
    const GroundLayer layer = { "debug stain", debug, catch_up_stain };
    if (!debug->stain || !ground_layer_register(grid, layer)) {
        ground_debug_shutdown(debug);
        return false;
    }
    return true;
}

void ground_debug_shutdown(GroundDebug *debug) {
    ground_field_free(debug->stain);
    *debug = (GroundDebug){ 0 };
}

void ground_debug_stain(GroundDebug *debug, Vec2 centre) {
    const float r = GROUND_STAIN_RADIUS_M;
    const Vec2 min = { centre.x - r, centre.y - r }, max = { centre.x + r, centre.y + r };
    const GroundRect rect = ground_prepare_write(debug->grid, ground_rect_covering(min, max));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            Vec2 at = ground_cell_centre((GroundCell){ ix, iy });
            float dx = at.x - centre.x, dy = at.y - centre.y;
            if (dx * dx + dy * dy <= r * r) {
                debug->stain[ground_index(debug->grid, ix, iy)] = 1.0f;
            }
        }
    }
}

void ground_debug_step(GroundDebug *debug, float calendar_dt_s) {
    fade_rect(debug, debug->grid->active, expf(-calendar_dt_s / GROUND_STAIN_TAU_S));
}

void ground_debug_draw_topdown(const GroundDebug *debug, const Terrain *terrain,
                               const ViewFrame *frame, Grid *world) {
    const Canvas c = { debug, terrain, frame, world,
                       ground_clip(debug->grid, debug->grid->active) };
    const GroundRect shown = shown_rect(&c);
    draw_stain_topdown(&c, shown);
    draw_edges_topdown(&c, shown);
}

void ground_debug_draw_side(const GroundDebug *debug, const Terrain *terrain,
                            const ViewFrame *frame, Grid *world) {
    const Canvas c = { debug, terrain, frame, world,
                       ground_clip(debug->grid, debug->grid->active) };
    draw_stain_side(&c);
    draw_ticks_side(&c);
}

/* the closed form of ground_debug_step: n steps of exp(-dt / tau) are exp(-n dt / tau) */
static void catch_up_stain(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    GroundDebug *debug = state;
    debug->wake_count++;
    debug->last_slept_s = elapsed_calendar_s;
    fade_rect(debug, tile_rect, expf(-elapsed_calendar_s / GROUND_STAIN_TAU_S));
}

static void fade_rect(GroundDebug *debug, GroundRect rect, float keep) {
    const GroundRect stored = ground_clip(debug->grid, rect);
    for (int32_t iy = stored.iy0; iy < stored.iy1; iy++) {
        float *west = debug->stain + ground_index(debug->grid, stored.ix0, iy);
        fade_row(west, stored.ix1 - stored.ix0, keep);
    }
}

static void fade_row(float *restrict cell, int32_t cols, float keep) {
    for (int32_t col = 0; col < cols; col++) {
        float faded = cell[col] * keep;
        cell[col] = faded > GROUND_STAIN_GONE ? faded : 0.0f;
    }
}

/* the awake cells that can be on the screen */
static GroundRect shown_rect(const Canvas *c) {
    const WorldRect seen =
        view_world_rect(c->frame, c->terrain->min_height_m, c->terrain->max_height_m);
    const GroundRect cells =
        ground_rect_covering((Vec2){ seen.x0, seen.y0 }, (Vec2){ seen.x1, seen.y1 });
    return ground_rect_intersect(c->awake, cells);
}

static void draw_stain_topdown(const Canvas *c, GroundRect shown) {
    const GroundGrid *grid = c->debug->grid;
    for (int32_t iy = shown.iy0; iy < shown.iy1; iy++) {
        for (int32_t ix = shown.ix0; ix < shown.ix1; ix++) {
            const float stain = c->debug->stain[ground_index(grid, ix, iy)];
            if (stain > 0.0f) {
                draw_stain_cell(c, (GroundCell){ ix, iy }, stain);
            }
        }
    }
}

/* Every screen cell whose centre lies in the ground cell: no gap and no overlap at any zoom. One
 * height per ground cell, so on a steep slope a cell can sit one row off its ground. */
static void draw_stain_cell(const Canvas *c, GroundCell ground, float stain) {
    const Cell cell = stain_cell(stain);
    const float reach = GROUND_CELL_M / 2;
    const Vec2 at = ground_cell_centre(ground);
    const float height_m = terrain_height(c->terrain, at.x, at.y);
    const float depth_m = view_project(c->frame, (Vec3){ at.x, at.y, height_m }).depth_m;
    const ScreenPos north_west =
        view_project(c->frame, (Vec3){ at.x - reach, at.y + reach, height_m });
    const ScreenPos south_east =
        view_project(c->frame, (Vec3){ at.x + reach, at.y - reach, height_m });
    const int32_t row_end = first_cell_past(south_east.row);
    const int32_t col_end = first_cell_past(south_east.col);
    for (int32_t row = first_cell_past(north_west.row); row < row_end; row++) {
        for (int32_t col = first_cell_past(north_west.col); col < col_end; col++) {
            paint_ground(c->world, (CellPos){ col, row }, depth_m, cell);
        }
    }
}

/* a dot per ground cell along each edge, so the dots keep their place when the view scrolls */
static void draw_edges_topdown(const Canvas *c, GroundRect shown) {
    /* tile edges are the multiples of GROUND_TILE_CELLS; the first may lie just off the screen */
    const int32_t first_ix = shown.ix0 - shown.ix0 % GROUND_TILE_CELLS;
    const int32_t first_iy = shown.iy0 - shown.iy0 % GROUND_TILE_CELLS;
    for (int32_t ix = first_ix; ix <= shown.ix1; ix += GROUND_TILE_CELLS) {
        for (int32_t iy = shown.iy0; iy <= shown.iy1; iy++) {
            draw_edge_dot(c, (GroundCell){ ix, iy }, ':');
        }
    }
    for (int32_t iy = first_iy; iy <= shown.iy1; iy += GROUND_TILE_CELLS) {
        for (int32_t ix = shown.ix0; ix <= shown.ix1; ix++) {
            draw_edge_dot(c, (GroundCell){ ix, iy }, '-');
        }
    }
}

/* at the cell's south-west corner */
static void draw_edge_dot(const Canvas *c, GroundCell corner, char glyph) {
    const Vec2 at = { (float)corner.ix * GROUND_CELL_M, (float)corner.iy * GROUND_CELL_M };
    const ScreenPos dot = project_ground(c, at);
    const CellPos cell = { floor_to_i32(dot.col), floor_to_i32(dot.row) };
    paint_ground(c->world, cell, dot.depth_m, cell_of(glyph, EDGE_COLOUR));
}

static void draw_stain_side(const Canvas *c) {
    for (int32_t col = 0; col < c->world->cols; col++) {
        const Vec2 at = { view_column_x(c->frame, col), c->frame->focus.y };
        const float stain = stain_at(c, at);
        if (stain > 0.0f) {
            const ScreenPos surface = project_ground(c, at);
            const CellPos cell = { col, floor_to_i32(surface.row) };
            paint_ground(c->world, cell, surface.depth_m, stain_cell(stain));
        }
    }
}

static void draw_ticks_side(const Canvas *c) {
    const float y = c->frame->focus.y;
    const int32_t iy = floor_to_i32(y * GROUND_CELLS_PER_M);
    if (iy < c->awake.iy0 || iy >= c->awake.iy1) {
        return;
    }
    for (int32_t ix = c->awake.ix0; ix <= c->awake.ix1; ix += GROUND_TILE_CELLS) {
        const ScreenPos surface = project_ground(c, (Vec2){ (float)ix * GROUND_CELL_M, y });
        const int32_t col = floor_to_i32(surface.col), row = floor_to_i32(surface.row);
        for (int32_t depth = 1; depth <= SIDE_TICK_ROWS; depth++) {
            paint_ground(c->world, (CellPos){ col, row + depth }, surface.depth_m,
                         cell_of('|', EDGE_COLOUR));
        }
    }
}

/* 0 where the ground is asleep or not stored */
static float stain_at(const Canvas *c, Vec2 pos) {
    const GroundCell cell = ground_cell_of(pos);
    if (!ground_rect_contains(c->awake, cell)) {
        return 0.0f;
    }
    return c->debug->stain[ground_index(c->debug->grid, cell.ix, cell.iy)];
}

static ScreenPos project_ground(const Canvas *c, Vec2 pos) {
    const float height_m = terrain_height(c->terrain, pos.x, pos.y);
    return view_project(c->frame, (Vec3){ pos.x, pos.y, height_m });
}

/* Recolours a cell and leaves its depth: a mark lies on the ground, not in front of it, or it
 * would hide the feet that stand on it. Nothing is painted where something nearer covers the spot,
 * by more than the depth the ground varies within one cell. */
static void paint_ground(Grid *world, CellPos at, float depth_m, Cell cell) {
    if (grid_contains(world, at) &&
        depth_m - GROUND_CELL_M <= world->depth_m[at.col + at.row * world->cols]) {
        grid_put(world, at, cell);
    }
}

static Cell stain_cell(float stain) {
    const int32_t levels = (int32_t)sizeof STAIN_RAMP - 1;
    int32_t level = (int32_t)clampf(stain * (float)levels, 0, (float)levels - 1);
    float brightness = STAIN_MIN_BRIGHTNESS + (1.0f - STAIN_MIN_BRIGHTNESS) * stain;
    return cell_of(STAIN_RAMP[level], rgb_scaled(STAIN_COLOUR, brightness));
}

/* the first cell whose centre is at or past edge (cells are 1 wide, centres at + 0.5):
 * ceil(edge - 0.5), written with the inline floor */
static int32_t first_cell_past(float edge) {
    return -floor_to_i32(0.5f - edge);
}
