#include "terrain_draw.h"

#include <math.h>

#include "ground_look.h"
#include "ground_sea.h"

#define MAP_RIVER_SIDE_M 100 /* the map draws streams that drain a square of this side, 1 ha */
#define MAP_RIVER_LIFT_ROWS 2.0f
#define MAP_PATH_LIFT_ROWS 2.5f
#define MAP_RIVER_PAPER 4 /* step of cell_paper */
#define MAP_PATH_PAPER 11
static const Rgb MAP_RIVER = { 140, 215, 255 };
static const Rgb MAP_PATH = { 255, 236, 190 };

typedef struct { /* one ground pass: what its row loop reads and writes */
    const ViewFrame *frame;
    Grid *grid;
    int32_t *top_rows; /* per column: the highest grid row filled so far */
    const GroundSheet *sheet;
    const GroundPalette *palette;
    float sea_level_m, wave_s;
    LookLattice lattice;
} GroundPass;

typedef struct {        /* columns of a row that lie side by side in the sheet too */
    int32_t col, count; /* on the grid */
} ColumnRun;

static LookLattice lattice_of(const ViewFrame *f);
static void draw_ground_rows(const GroundPass *pass, int32_t nearest, int32_t farthest);
static void draw_ground_run(const GroundPass *pass, int32_t row, ColumnRun run);
static void draw_map_lines(MappedLand land, const ViewFrame *f, Grid *grid);

/* Near (south) to far. Every column remembers the highest grid row it has filled. A sample that
 * lands above that mark fills down to it, so a slope facing the camera leaves no gap; one that
 * lands at or below it is hidden behind nearer ground and is skipped. Sample row r is the ground
 * that would fill grid row r if it were flat at sea level. The rows sampled beyond the screen grow
 * with the relief in sight, not with the peak at the other end of the island; a relief that needs
 * more of them than the sheet holds is drawn in bands. */
void terrain_draw_topdown(MappedLand land, const SimClock *clock, const ViewFrame *f,
                          ViewOut *out) {
    const Terrain *t = land.terrain;
    const GroundPass pass = { .frame = f,
                              .grid = &out->world,
                              .top_rows = out->top_rows,
                              .sheet = &out->ground_sheet,
                              .palette = out->ground_palette,
                              .sea_level_m = t->sea_level_m,
                              .wave_s = ground_wave_s(clock, f->alpha),
                              .lattice = lattice_of(f) };
    for (int32_t col = 0; col < f->cols; col++) {
        out->top_rows[col] = f->rows;
    }
    const HeightRange heights = view_heights_in_sight(t, f, 0);
    const int32_t nearest = f->rows - 1 + (int32_t)ceilf(heights.highest_m * f->row_per_z_m);
    const int32_t farthest = (int32_t)ceilf(heights.lowest_m * f->row_per_z_m - 0.5f);
    const int32_t band = GROUND_SHEET_ROWS - 2; /* with a row more on each side */
    for (int32_t row = nearest; row >= farthest; row -= band) {
        const int32_t last = row - band + 1 > farthest ? row - band + 1 : farthest;
        ground_sheet_cover(&out->ground_sheet, land, &pass.lattice,
                           (SheetRect){ f->origin_col, f->origin_row + last - 1,
                                        f->origin_col + f->cols, f->origin_row + row + 2 });
        draw_ground_rows(&pass, row, last);
    }
    if (look_is_map(&pass.lattice)) {
        draw_map_lines(land, f, &out->world);
    }
}

/* the frame's cells as cells of the world; while the zoom glides they lie a little beside them */
static LookLattice lattice_of(const ViewFrame *f) {
    const float m_per_row = 1 / f->rpm;
    return (LookLattice){ f->m_per_col,
                          m_per_row,
                          { f->origin.x - (float)f->origin_col * f->m_per_col,
                            f->origin.y + (float)f->origin_row / f->rpm } };
}

static void draw_ground_rows(const GroundPass *pass, int32_t nearest, int32_t farthest) {
    const ViewFrame *f = pass->frame;
    for (int32_t row = nearest; row >= farthest; row--) {
        ColumnRun run = { 0, 0 };
        for (; run.col < f->cols; run.col += run.count) {
            run.count = ground_sheet_run(pass->sheet, f->origin_col + run.col, f->cols - run.col);
            draw_ground_run(pass, row, run);
        }
    }
}

/* The depth written is the farthest of this sample and its neighbours south and north, so the
 * cell is never nearer than any ground it shows and feet standing anywhere in it are not behind
 * it. Depth falls to the north on a face steeper than the view ray, so there the farthest ground
 * a filled span shows is the southern one.
 * `landed` is truncated, not floored: the two differ only above the grid's top row, and there
 * the row is clamped to 0 either way.
 * PERF: no libm call, float floor or colour maths per cell (a palette lookup instead): this was
 * 0.160 ms -> 0.075 ms per frame when the ground was two colours. */
static void draw_ground_run(const GroundPass *pass, int32_t row, ColumnRun run) {
    const ViewFrame *f = pass->frame;
    const GroundSheet *sheet = pass->sheet;
    Grid *g = pass->grid;
    const int32_t world_col = f->origin_col + run.col, world_row = f->origin_row + row;
    const float *here = sheet->height_m + ground_sheet_index(sheet, world_col, world_row);
    const float *south = sheet->height_m + ground_sheet_index(sheet, world_col, world_row + 1);
    const float *north = sheet->height_m + ground_sheet_index(sheet, world_col, world_row - 1);
    const LookCode *codes = sheet->code + ground_sheet_index(sheet, world_col, world_row);
    int32_t looks[GROUND_LOOK_COLS];
    ground_look_waves(&pass->lattice, pass->wave_s,
                      (LookSpan){ world_col, world_row, run.count, 1 }, codes, looks);
    const float row_per_z = f->row_per_z_m, depth_per_z = f->depth_per_z_m;
    const float row_at_sea_level = (float)row + 0.5f, sea_level_m = pass->sea_level_m;
    const float y = f->origin.y - row_at_sea_level / f->rpm, row_m = 1 / f->rpm;
    const int32_t cols = g->cols;
    int32_t *top_rows = pass->top_rows + run.col;
    for (int32_t i = 0; i < run.count; i++) {
        const int32_t top = top_rows[i];
        const bool sea = here[i] < sea_level_m;
        const float surface_m = sea ? sea_level_m : here[i];
        int32_t landed = (int32_t)(row_at_sea_level - surface_m * row_per_z);
        if (landed >= top) {
            continue;
        }
        landed = landed < 0 ? 0 : landed;
        float depth_m = y + surface_m * depth_per_z;
        const float depth_south = sea ? depth_m : y - row_m + south[i] * depth_per_z;
        const float depth_north = sea ? depth_m : y + row_m + north[i] * depth_per_z;
        depth_m = depth_south > depth_m ? depth_south : depth_m;
        depth_m = depth_north > depth_m ? depth_north : depth_m;
        const FlaggedCell cell = pass->palette->cells[looks[i]];
        const int32_t col = run.col + i;
        for (int32_t at = col + landed * cols; at < col + top * cols; at += cols) {
            g->cells[at] = cell.cell;
            g->flags[at] = cell.flags;
            g->depth_m[at] = depth_m;
        }
        top_rows[i] = landed;
    }
}

/* A stream or a path is a few posts wide and a cell of the map covers dozens, so the cells cannot
 * look for them: they look for their cells. Paths over rivers: there is the ford. */
static void draw_map_lines(MappedLand land, const ViewFrame *f, Grid *grid) {
    const Terrain *t = land.terrain;
    const FlaggedCell water = { cell_of('~', MAP_RIVER),
                                (uint8_t)(CELL_SOLID | cell_paper(MAP_RIVER_PAPER)) };
    const FlaggedCell path = { cell_of(':', MAP_PATH),
                               (uint8_t)(CELL_SOLID | cell_paper(MAP_PATH_PAPER)) };
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        const bool is_path = land.biomes->biome && land.biomes->biome[post] == BIOME_PATH;
        const bool is_river = t->catchment &&
                              t->catchment[post] >= CATCHMENT_STEPS_PER_M * MAP_RIVER_SIDE_M &&
                              t->height[post] >= t->sea_level_m;
        if (!is_path && !is_river) {
            continue;
        }
        const Vec3 at = { (float)(post % t->posts_x), (float)(post / t->posts_x), t->height[post] };
        const ScreenPos on_screen = view_project(f, at);
        const CellPos cell = { floor_to_i32(on_screen.col), floor_to_i32(on_screen.row) };
        /* in front of the ground of its own cell */
        const float lift_rows = is_path ? MAP_PATH_LIFT_ROWS : MAP_RIVER_LIFT_ROWS;
        grid_put_flagged(grid, cell, on_screen.depth_m - lift_rows / f->rpm,
                         is_path ? path : water);
    }
}
