#include "grass_draw.h"

#include "clock.h"
#include "grass_blade.h"
#include "hash.h"

#define MIN_CPM 4.0f   /* zoomed out further than this a blade is less than a cell: a map */
#define TALLEST_M 1.0f /* no blade reaches further than this from its foot */
#define SHARE_SALT 0x73686172u

/* how many of a tuft's blades are drawn: all of them close up, fewer the smaller they get, or
 * the gaps between them close and the meadow turns into a flat texture */
#define SHARE_PER_CPM (1.0f / 32.0f) /* times the world columns per metre */
#define SIDE_SHARE_IN_FRONT 0.12f    /* the side view looks along the rows: far fewer */
#define SIDE_SHARE 0.5f              /* at the cut, and thinning out with the distance behind it */
#define SIDE_THIN_OUT_M 1.0f         /* half of SIDE_SHARE at this distance */
#define SIDE_FAR_M 8.0f              /* none further behind than this */
#define SIDE_FADE_M 3.0f             /* half brightness at this distance behind the cut */

#define DARKEST_BLADE 0.40f   /* brightness of a blade of tone 0; 1 for tone 1 */
#define FOOT_BRIGHTNESS 0.45f /* of the tip's: light falls in from above */
#define BROAD_ABOVE 0.4f      /* blades wider than this are heavy strokes, the others hairs */
#define FLAT_COLS_PER_ROW 2.5f
#define FULL_SHADE 256u /* shades are fixed point: this is 1 */

/* the bare ground's own colour where nothing is drawn (eye.c), and how much of its light the grass
 * over it takes away */
static const Rgb SOIL_COLOUR = { 28, 27, 24 };
#define CANOPY_SHADE 0.8f
#define SOIL_SHADES 256 /* one per value of the cover field */

typedef struct {
    Rgb colour;
    float share; /* times the share of blades that is drawn */
} SpeciesLook;

static const SpeciesLook SPECIES_LOOK[GRASS_SPECIES_COUNT] = {
    [GRASS_ZOYSIA] = { { 76, 158, 62 }, 2 }, /* short, but twenty times as many shoots */
    [GRASS_IMPERATA] = { { 88, 188, 66 }, 1 },
};

/* the glyphs of a piece that climbs one row: 0 a column to the west, 1 straight up, 2 to the east
 */
typedef uint8_t StrokeGlyphs[3];
static const StrokeGlyphs HAIR = { '\\' - GLYPH_FIRST, '|' - GLYPH_FIRST, '/' - GLYPH_FIRST };
static const StrokeGlyphs BROAD = { GLYPH_STROKE_BACKSLASH, GLYPH_STROKE_BAR, GLYPH_STROKE_SLASH };
static const uint8_t FLAT_GLYPH = '_' - GLYPH_FIRST; /* its ink spans the cell */

typedef struct { /* what a draw call reads and writes */
    const Grass *grass;
    const Terrain *terrain;
    const ViewFrame *frame;
    Grid *grid;     /* the figure grid: a blade is a line of its small cells */
    float before_s; /* how long before the state of the sway the picture is */
} Canvas;

/* A blade on the grid, in fine cells. At s = 0 (foot) .. 1 (tip) it has climbed s of `climb` and
 * bent s * s of `bend`: it leaves the ground upright and curves over. */
typedef struct {
    ScreenPos foot;
    float bend_cols, bend_rows, bend_depth_m;
    float climb_rows, climb_depth_m;
    Rgb colour;
    uint8_t flags;
    const uint8_t *glyphs; /* a StrokeGlyphs */
} Stroke;

static bool has_blades_to_show(const Grass *grass, const ViewFrame *frame);
static Canvas canvas_of(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out);
static GroundRect cells_in_sight(const Canvas *c);
static void draw_row(const Canvas *c, GroundRect rect, int32_t iy, float share);
static float side_share(const ViewFrame *frame, float y);
static void draw_tuft(const Canvas *c, GroundCell cell, int32_t index, float share);
static void draw_blade(const Canvas *c, const GrassBlade *blade, GrassTip tip, Rgb colour);
static void draw_stroke(Grid *grid, const Stroke *stroke);
static bool misses_grid(const Grid *grid, const Stroke *stroke);
static bool is_in_sight(const Grid *grid, CellPos at, float depth_m);
static void put_piece(Grid *grid, const Stroke *stroke, CellPos at, float depth_m, Cell ink);
static uint8_t glyph_of_piece(const uint8_t *glyphs, float cols, float rows, CellPos step);
static Rgb shaded(Rgb colour, uint32_t shade);

void grass_shade_ground(const Grass *grass, const ViewFrame *frame, Grid *world) {
    if (!has_blades_to_show(grass, frame)) {
        return;
    }
    const GroundRect bounds = ground_bounds(grass->grid);
    Cell soil[SOIL_SHADES];
    for (int32_t shade = 0; shade < SOIL_SHADES; shade++) {
        const float light = 1 - CANOPY_SHADE * (float)shade / (SOIL_SHADES - 1);
        soil[shade] = cell_glyph(GLYPH_FILL, rgb_scaled(SOIL_COLOUR, light));
    }
    for (int32_t row = 0; row < world->rows; row++) {
        for (int32_t col = 0; col < world->cols; col++) {
            const int32_t i = col + row * world->cols;
            const ScreenPos middle = { (float)col + 0.5f, (float)row + 0.5f, world->depth_m[i] };
            const Vec3 at = view_unproject(frame, middle);
            const Vec2 pos = { at.x, at.y };
            if (!ground_rect_contains(bounds, ground_cell_of(pos))) {
                continue;
            }
            const int32_t cover =
                (int32_t)ground_sample_u8(grass->cover, ground_taps(grass->grid, pos));
            if (cover > 0) {
                world->cells[i] = soil[cover];
            }
        }
    }
}

void grass_draw_topdown(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out) {
    if (!has_blades_to_show(grass, frame)) {
        return;
    }
    const Canvas c = canvas_of(grass, terrain, frame, out);
    const GroundRect rect = cells_in_sight(&c);
    const float share = clampf(frame->cpm * SHARE_PER_CPM, 0, 1);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        draw_row(&c, rect, iy, share);
    }
}

void grass_draw_side(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                     ViewOut *out) {
    if (!has_blades_to_show(grass, frame)) {
        return;
    }
    const Canvas c = canvas_of(grass, terrain, frame, out);
    const GroundRect rect = cells_in_sight(&c);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const float y = ground_cell_centre((GroundCell){ rect.ix0, iy }).y;
        if (y < frame->focus.y + SIDE_FAR_M) {
            draw_row(&c, rect, iy, side_share(frame, y));
        }
    }
}

static bool has_blades_to_show(const Grass *grass, const ViewFrame *frame) {
    return grass->is_sown && frame->cpm >= MIN_CPM;
}

static Canvas canvas_of(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out) {
    return (Canvas){ grass, terrain, frame, &out->fine, (1 - frame->alpha) * SIM_DT_S };
}

/* every tuft that can reach into the picture.
 * ponytail: it grows with the lowest and highest ground anywhere on the map; with real relief take
 * the heights near the view, as the top-down ground pass will. */
static GroundRect cells_in_sight(const Canvas *c) {
    const WorldRect seen =
        view_world_rect(c->frame, c->terrain->min_height_m, c->terrain->max_height_m + TALLEST_M);
    const Vec2 min = { seen.x0 - TALLEST_M, seen.y0 }, max = { seen.x1 + TALLEST_M, seen.y1 };
    return ground_clip(c->grass->grid, ground_rect_covering(min, max));
}

static void draw_row(const Canvas *c, GroundRect rect, int32_t iy, float share) {
    const int32_t west = ground_index(c->grass->grid, rect.ix0, iy) - rect.ix0;
    for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
        if (c->grass->cover[west + ix]) {
            draw_tuft(c, (GroundCell){ ix, iy }, west + ix, share);
        }
    }
}

static float side_share(const ViewFrame *frame, float y) {
    const float behind = (y - frame->focus.y) / SIDE_THIN_OUT_M;
    return behind < 0 ? SIDE_SHARE_IN_FRONT : SIDE_SHARE / (1 + behind * behind);
}

/* The share decides how many blades are drawn, always the first ones, and the cell's own hash
 * rounds it: a blade is there or not whatever the camera's position is. */
static void draw_tuft(const Canvas *c, GroundCell cell, int32_t index, float share) {
    const Grass *grass = c->grass;
    const SpeciesLook *look = &SPECIES_LOOK[grass->species[index]];
    const float drawn = clampf(share * look->share, 0, 1) * GRASS_CELL_BLADES;
    const float blades = drawn * (float)grass->cover[index] / 255.0f;
    const int32_t count = (int32_t)(blades + hash_unit(cell.ix, cell.iy, SHARE_SALT));
    if (count == 0) {
        return;
    }
    const GrassSway sway = grass_sway_at(grass, cell);
    const float length_m = (float)grass->length_cm[index] * GRASS_M_PER_CM;
    for (int32_t nth = 0; nth < count; nth++) {
        const GrassBlade blade = grass_blade(grass->seed, cell, nth, length_m);
        draw_blade(c, &blade, grass_blade_tip(&blade, sway, c->before_s), look->colour);
    }
}

static void draw_blade(const Canvas *c, const GrassBlade *blade, GrassTip tip, Rgb colour) {
    const ViewFrame *f = c->frame;
    const Vec3 foot = { blade->foot_m.x, blade->foot_m.y,
                        terrain_height(c->terrain, blade->foot_m.x, blade->foot_m.y) };
    const SlabLook look = view_slab_look(f, foot, tip.up);
    if (look.slab == SLAB_OUT) {
        return;
    }
    float brightness = look.brightness * lerpf(DARKEST_BLADE, 1, blade->tone);
    if (f->row_per_y_m == 0 && foot.y > f->focus.y) {
        brightness /= 1 + (foot.y - f->focus.y) / SIDE_FADE_M;
    }
    const ScreenPos at = view_project(f, foot);
    const Stroke stroke = {
        .foot = { at.col * FINE_SCALE, at.row * FINE_SCALE, at.depth_m },
        .bend_cols = tip.east * f->cpm * FINE_SCALE,
        .bend_rows = -tip.north * f->row_per_y_m * FINE_SCALE,
        .bend_depth_m = tip.north,
        .climb_rows = -tip.up * f->row_per_z_m * FINE_SCALE,
        .climb_depth_m = tip.up * f->depth_per_z_m,
        .colour = rgb_scaled(colour, brightness),
        .flags = look.flags,
        .glyphs = blade->width > BROAD_ABOVE ? BROAD : HAIR,
    };
    draw_stroke(c->grid, &stroke);
}

/* In pieces of one glyph each, darker towards the foot, so many that none of them covers more than
 * a row and a column: the bend is steepest at the tip, where it moves twice its mean. */
static void draw_stroke(Grid *grid, const Stroke *stroke) {
    if (misses_grid(grid, stroke)) {
        return;
    }
    const float foot_rows = fabsf(stroke->climb_rows);
    const float tip_rows = fabsf(stroke->climb_rows + 2 * stroke->bend_rows);
    const float rows = foot_rows > tip_rows ? foot_rows : tip_rows;
    const float cols = fabsf(2 * stroke->bend_cols);
    const int32_t pieces = 1 + (int32_t)(rows > cols ? rows : cols);
    const float per_piece = 1.0f / (float)pieces;
    float col = stroke->foot.col, row = stroke->foot.row;
    for (int32_t i = 0; i < pieces; i++) {
        const float end = (float)(i + 1) * per_piece, mid = ((float)i + 0.5f) * per_piece;
        const float end_col = stroke->foot.col + stroke->bend_cols * end * end;
        const float end_row =
            stroke->foot.row + (stroke->climb_rows + stroke->bend_rows * end) * end;
        const CellPos cell = { floor_to_i32((col + end_col) * 0.5f),
                               floor_to_i32((row + end_row) * 0.5f) };
        const float depth_m =
            stroke->foot.depth_m + (stroke->climb_depth_m + stroke->bend_depth_m * mid) * mid;
        if (is_in_sight(grid, cell, depth_m)) {
            const CellPos step = { floor_to_i32(end_col) - floor_to_i32(col),
                                   floor_to_i32(end_row) - floor_to_i32(row) };
            const uint8_t glyph =
                glyph_of_piece(stroke->glyphs, end_col - col, end_row - row, step);
            const uint32_t shade =
                (uint32_t)(int32_t)(lerpf(FOOT_BRIGHTNESS, 1, mid) * (float)FULL_SHADE);
            put_piece(grid, stroke, cell, depth_m,
                      cell_glyph(glyph, shaded(stroke->colour, shade)));
        }
        col = end_col;
        row = end_row;
    }
}

/* PERF: asked before the glyph and the colour are worked out, 0.92 -> 0.76 ms (make bench): the
 * tufts come near to far, so much of a meadow is behind blades that are drawn already. */
static bool is_in_sight(const Grid *grid, CellPos at, float depth_m) {
    return grid_contains(grid, at) && depth_m < grid->depth_m[at.col + at.row * grid->cols];
}

static void put_piece(Grid *grid, const Stroke *stroke, CellPos at, float depth_m, Cell ink) {
    if (!(stroke->flags & CELL_GHOST) || view_ghost_keeps(at)) {
        grid_put_flagged(grid, at, depth_m, (FlaggedCell){ ink, stroke->flags });
    }
}

/* a curve lies between its foot and its tip, but for the row it may rise above both */
static bool misses_grid(const Grid *grid, const Stroke *stroke) {
    const float foot_col = stroke->foot.col, tip_col = foot_col + stroke->bend_cols;
    const float top_row =
        stroke->foot.row + stroke->climb_rows - (stroke->bend_rows < 0 ? -stroke->bend_rows : 0);
    const float bottom_row = stroke->foot.row + (stroke->bend_rows > 0 ? stroke->bend_rows : 0);
    return (foot_col < 0 && tip_col < 0) || bottom_row < 0 || top_row >= (float)grid->rows ||
           (foot_col >= (float)grid->cols && tip_col >= (float)grid->cols);
}

/* A slight lean is a run of uprights with a slant wherever the line changes column, and one that is
 * nearly flat is a run of flat strokes with a slant wherever it changes row, so it stays joined.
 * cols and rows: what the piece covers; step: from the cell of its start to the cell of its end. */
static uint8_t glyph_of_piece(const uint8_t *glyphs, float cols, float rows, CellPos step) {
    const bool is_flat = fabsf(cols) > FLAT_COLS_PER_ROW * fabsf(rows);
    if (is_flat && step.row == 0) {
        return FLAT_GLYPH;
    }
    const int32_t across = is_flat ? (cols > 0 ? 1 : -1) : (step.col > 0) - (step.col < 0);
    return glyphs[1 + (rows > 0 ? -across : across)]; /* rows > 0: it bends down */
}

static Rgb shaded(Rgb colour, uint32_t shade) {
    return (Rgb){ (uint8_t)(colour.r * shade / FULL_SHADE),
                  (uint8_t)(colour.g * shade / FULL_SHADE),
                  (uint8_t)(colour.b * shade / FULL_SHADE) };
}
