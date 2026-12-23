#include "grass_draw.h"

#include <stdlib.h>

#include "clock.h"
#include "grass_blade.h"
#include "grass_contact.h"
#include "grass_trail.h"
#include "hash.h"

#define SHORTEST_M 1e-3f /* added to a divisor, where a tuft of length 0 would make it 0 */
#define SHARE_SALT 0x73686172u

/* How many of a tuft's blades are drawn: all of them close up, half at the usual zoom, and fewer
 * the smaller a tuft is on the screen, or the gaps between the blades close and the meadow turns
 * into a flat texture. The power is between 1, the same amount of ink at any zoom, and 2, the same
 * number of blades, which costs the same at any zoom but leaves a wide meadow bare. */
#define ALL_BLADES_CPM 32.0f
#define USUAL_CPM 16.0f
#define USUAL_SHARE 0.5f
#define THIN_OUT_POWER 1.5f
#define SIDE_SHARE 0.5f           /* the side view looks along the rows: fewer behind the cut */
#define SIDE_THIN_OUT_M 1.0f      /* half of SIDE_SHARE at this distance behind it */
#define SIDE_SHARE_IN_FRONT 0.12f /* and few in front of her, from this far on: */
#define SIDE_FRONT_M 1.0f
#define SIDE_FAR_M 8.0f    /* none further behind than this */
#define SIDE_FADE_M 3.0f   /* half brightness at this distance behind the cut */
#define SIDE_DARKEST 0.25f /* a blade in front of lit earth is no black line */

#define DARKEST_BLADE 0.40f /* brightness of a blade of tone 0; 1 for tone 1 */
/* The light comes from above, so a blade is as bright as the sky sees it broad: upright it shows
 * its edge, bent over its whole face. This is what makes a gust visible from far; the side view
 * shows only a strip of grass and needs more of it. */
#define UPRIGHT_LIGHT 0.75f
#define SIDE_UPRIGHT_LIGHT 0.45f
#define LYING_LIGHT_PERCENT 130
#define LYING_LIGHT (LYING_LIGHT_PERCENT / 100.0f)
#define BRIGHTEST_COLOUR 188 /* the largest part of a colour in SPECIES_LOOK */
#if BRIGHTEST_COLOUR * LYING_LIGHT_PERCENT > 255 * 100
#error "a bright blade that lies flat runs over the 255 of a colour"
#endif
#define FOOT_BRIGHTNESS 0.45f /* of the tip's: light falls in from above */
#define BROAD_ABOVE 0.4f      /* blades wider than this are heavy strokes, the others hairs */
#define FLAT_COLS_PER_2_ROWS 9
#define BLADES_PER_COVER (GRASS_CELL_BLADES / 255.0f) /* of the 255 steps of the cover */
#define ROW_PART 256     /* cells of a row that are counted at a time */
#define BATCH_BLADES 256 /* blades that are worked out at a time */
#define FIXED_BITS 16    /* positions along a stroke: 1/65536 of a cell */
#define FULL_SHADE 256   /* shades are fixed point: this is 1 */

typedef struct {
    Rgb colour;
    float share; /* times the share of blades that is drawn */
} SpeciesLook;

static const SpeciesLook SPECIES_LOOK[GRASS_SPECIES_COUNT] = {
    [GRASS_ZOYSIA] = { { 76, 158, 62 }, 2 }, /* short, but twenty times the shoots */
    [GRASS_IMPERATA] = { { 88, BRIGHTEST_COLOUR, 66 }, 1 },
};

/* the glyphs of a piece that climbs one row: 0 a column to the west, 1 straight up, 2 to the east
 */
typedef uint8_t StrokeGlyphs[3];
static const StrokeGlyphs HAIR = { '\\' - GLYPH_FIRST, '|' - GLYPH_FIRST, '/' - GLYPH_FIRST };
static const StrokeGlyphs BROAD = { GLYPH_STROKE_BACKSLASH, GLYPH_STROKE_BAR, GLYPH_STROKE_SLASH };
/* A flat piece takes the one of two lines from edge to edge that is nearer to it: in the middle of
 * the cell, or on its bottom edge. With one of them alone a meadow pressed flat turns into ruled
 * lines a row apart. */
static const uint8_t FLAT_MIDDLE = GLYPH_BOX_H, FLAT_LOW = '_' - GLYPH_FIRST;
#define FLAT_LOW_FROM ((1 << FIXED_BITS) * 2 / 3) /* of a row, half way between the two */

/* How a shoot lies that was trodden flat, and how much of its own droop it keeps. The shoots of a
 * tuft rise one after the other, each over the time in which this share of them does. */
#define LYING_LEAN_RAD 1.3f
#define LYING_DISORDER 0.5f
#define RISING_SHARE 0.25f
#define LIES_SALT 0x6c696573u
#define GOLDEN_TURN 0.618034f /* its multiples spread evenly over a turn */

typedef struct { /* what a draw call reads and writes */
    const Grass *grass;
    const Terrain *terrain;
    const ViewFrame *frame;
    Grid *grid;     /* the figure grid: a blade is a line of its small cells */
    float before_s; /* how long before the state of the sway the picture is */
    GrassObstacle obstacles[GRASS_MAX_OBSTACLES]; /* where they are in the picture */
} Canvas;

/* The blades of some tufts of one row. They go through the steps of draw_batch together, a field
 * per quantity, so that the arithmetic is done for four blades at a time. */
typedef struct {
    int32_t count, iy;
    /* add_tuft: from the tuft */
    int32_t ix[BATCH_BLADES], nth[BATCH_BLADES];
    const SpeciesLook *look[BATCH_BLADES];
    float length_m[BATCH_BLADES], full_length_m[BATCH_BLADES];
    float lean_x[BATCH_BLADES], lean_y[BATCH_BLADES], rate_x[BATCH_BLADES], rate_y[BATCH_BLADES];
    float way_x[BATCH_BLADES], way_y[BATCH_BLADES]; /* unit: which way it lies if it does */
    float lying[BATCH_BLADES];     /* 0 it sways with its tuft .. 1 it lies on the ground */
    uint64_t beside[BATCH_BLADES]; /* the obstacles near its tuft, a bit each */
    /* shape_blades, and bend_around for a blade beside something: the blade's own */
    float bent_x[BATCH_BLADES], bent_y[BATCH_BLADES]; /* its lean */
    float straight[BATCH_BLADES]; /* 1 a straight line, 0 upright at the foot and curving over */
    float blade_m[BATCH_BLADES];
    float foot_x[BATCH_BLADES], foot_y[BATCH_BLADES];
    float tip_east[BATCH_BLADES], tip_north[BATCH_BLADES], tip_up[BATCH_BLADES];
    float width[BATCH_BLADES], tone[BATCH_BLADES], brightness[BATCH_BLADES];
    /* stand_on_ground, and in the side view stand_in_side_view */
    float ground_m[BATCH_BLADES];
    float down_rows[BATCH_BLADES]; /* the blade is drawn this many figure rows below its place */
    uint8_t flags[BATCH_BLADES];
    bool is_out[BATCH_BLADES]; /* of the slab: not drawn */
} BladeBatch;

/* The same blades as lines on the figure grid, positions in fixed-point cells. A line leaves its
 * foot upright and curves over: at s = 0 (foot) .. 1 (tip) it has climbed s of its height and gone
 * s * s of its way to the side. One that is kinked at its foot goes straight, s of its way. It is
 * walked in equal steps of s, so each piece differs from the one before it by the same amount,
 * twice the bend. */
typedef struct {
    int32_t pieces[BATCH_BLADES]; /* 0: not in the picture */
    int32_t col[BATCH_BLADES], row[BATCH_BLADES];
    int32_t piece_cols[BATCH_BLADES], piece_rows[BATCH_BLADES]; /* the first piece */
    int32_t bend_cols[BATCH_BLADES], bend_rows[BATCH_BLADES];
    float depth_m[BATCH_BLADES], piece_depth_m[BATCH_BLADES], bend_depth_m[BATCH_BLADES];
    int32_t shade_step[BATCH_BLADES];
} StrokeBatch;

typedef struct { /* cells, in fixed point */
    int32_t col, row;
} Fixed2;

static Canvas canvas_of(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out);
static GroundRect cells_in_sight(const Canvas *c);
static void draw_row(const Canvas *c, GroundRect rect, int32_t iy, float share);
static void count_blades(const Grass *grass, GroundCell west, int32_t cells, float share,
                         int32_t out_counts[ROW_PART]);
static float share_at_zoom(float cpm);
static float side_share(const ViewFrame *frame, float y);
static void add_tuft(const Grass *grass, BladeBatch *batch, GroundCell cell, int32_t count);
static void lay_down(const Grass *grass, BladeBatch *batch, GroundCell cell, int32_t first);
static GroundCell nearest_awake(const Grass *grass, GroundCell cell);
static void draw_batch(const Canvas *c, BladeBatch *batch);
static void shape_blades(BladeBatch *batch, uint32_t seed, float before_s, float upright_light);
static inline void set_shape(BladeBatch *batch, int32_t i, Vec2 lean, float upright_light);
static void bend_around(const Canvas *c, BladeBatch *batch, float upright_light);
static void stand_on_ground(const Canvas *c, BladeBatch *batch);
static bool is_side_view(const ViewFrame *f);
static void stand_in_side_view(const Canvas *c, BladeBatch *batch);
static void lay_strokes(StrokeBatch *restrict strokes, const BladeBatch *restrict batch,
                        const ViewFrame *frame, const Grid *grid);
static void draw_stroke(Grid *grid, const BladeBatch *batch, const StrokeBatch *strokes, int32_t i);
static int32_t fixed(float v);
static int32_t fixed_floor(int32_t v);
static uint8_t glyph_of_piece(const uint8_t *glyphs, Fixed2 piece, CellPos step, int32_t row_part);
static Rgb shaded(Rgb colour, int32_t shade);

void grass_draw_topdown(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out) {
    if (!grass_has_blades_to_show(grass, frame)) {
        return;
    }
    const Canvas c = canvas_of(grass, terrain, frame, out);
    const GroundRect rect = cells_in_sight(&c);
    const float share = share_at_zoom(frame->cpm);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        draw_row(&c, rect, iy, share);
    }
}

void grass_draw_side(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                     ViewOut *out) {
    if (!grass_has_blades_to_show(grass, frame)) {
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

static Canvas canvas_of(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out) {
    Canvas c = { .grass = grass,
                 .terrain = terrain,
                 .frame = frame,
                 .grid = &out->fine,
                 .before_s = (1 - frame->alpha) * SIM_DT_S };
    for (int32_t i = 0; i < grass->obstacle_count; i++) {
        c.obstacles[i] = grass_obstacle_before(grass->obstacles[i], c.before_s);
    }
    return c;
}

/* every tuft that can reach into the picture */
static GroundRect cells_in_sight(const Canvas *c) {
    const HeightRange ground = view_heights_in_sight(c->terrain, c->frame, GRASS_TALLEST_M);
    const WorldRect seen =
        view_world_rect(c->frame, ground.lowest_m, ground.highest_m + GRASS_TALLEST_M);
    const Vec2 min = { seen.x0 - GRASS_TALLEST_M, seen.y0 },
               max = { seen.x1 + GRASS_TALLEST_M, seen.y1 };
    return ground_clip(c->grass->grid, ground_rect_covering(min, max));
}

static void draw_row(const Canvas *c, GroundRect rect, int32_t iy, float share) {
    const uint64_t beside_row = grass_obstacles_beside_row(c->grass, iy);
    BladeBatch batch;
    batch.iy = iy;
    batch.count = 0;
    for (int32_t west = rect.ix0; west < rect.ix1; west += ROW_PART) {
        const int32_t cells = rect.ix1 - west < ROW_PART ? rect.ix1 - west : ROW_PART;
        int32_t counts[ROW_PART];
        count_blades(c->grass, (GroundCell){ west, iy }, cells, share, counts);
        for (int32_t col = 0; col < cells; col++) {
            if (batch.count > BATCH_BLADES - GRASS_CELL_BLADES) {
                draw_batch(c, &batch);
                batch.count = 0;
            }
            if (counts[col] > 0) {
                const GroundCell cell = { west + col, iy };
                const uint64_t beside = grass_obstacles_beside(c->grass, cell, beside_row);
                add_tuft(c->grass, &batch, cell, counts[col]);
                for (int32_t i = batch.count - counts[col]; i < batch.count; i++) {
                    batch.beside[i] = beside;
                }
            }
        }
    }
    draw_batch(c, &batch);
}

/* The share decides how many blades of a tuft are drawn, always the first ones, and the cell's own
 * hash rounds it. So a blade does not depend on where the camera is, only on the zoom, and in the
 * side view on how far its row is from the cut. */
static void count_blades(const Grass *grass, GroundCell west, int32_t cells, float share,
                         int32_t out_counts[ROW_PART]) {
    const int32_t first = ground_index(grass->grid, west.ix, west.iy);
    float rounding[ROW_PART];
    for (int32_t col = 0; col < cells; col++) {
        rounding[col] = hash_unit(west.ix + col, west.iy, SHARE_SALT);
    }
    for (int32_t col = 0; col < cells; col++) {
        const float share_here = share * SPECIES_LOOK[grass->species[first + col]].share;
        const float per_cover = share_here < 1 ? share_here * BLADES_PER_COVER : BLADES_PER_COVER;
        const float left = (float)(UINT8_MAX - grass->wear[first + col]) * (1.0f / UINT8_MAX);
        const float cover = (float)grass->cover[first + col] * left;
        out_counts[col] = (int32_t)(per_cover * cover + rounding[col]);
    }
}

static float share_at_zoom(float cpm) {
    if (cpm < USUAL_CPM) {
        return USUAL_SHARE * powf(cpm / USUAL_CPM, THIN_OUT_POWER);
    }
    return clampf(cpm / ALL_BLADES_CPM, 0, 1);
}

/* no jumps: a row of tufts that comes past her thins out or fills in over a metre */
static float side_share(const ViewFrame *frame, float y) {
    const float behind_m = y - frame->focus.y, far = behind_m / SIDE_THIN_OUT_M;
    /* the rows lie behind each other: a tuft on the screen gets narrower, but there are no more */
    const float zoom = clampf(frame->cpm / USUAL_CPM, 0, 1);
    if (behind_m < 0) {
        return zoom *
               lerpf(SIDE_SHARE, SIDE_SHARE_IN_FRONT, clampf(-behind_m / SIDE_FRONT_M, 0, 1));
    }
    return zoom * SIDE_SHARE / (1 + far * far);
}

static void add_tuft(const Grass *grass, BladeBatch *batch, GroundCell cell, int32_t count) {
    const int32_t index = ground_index(grass->grid, cell.ix, cell.iy);
    const GrassSway sway = grass_sway_at(grass, nearest_awake(grass, cell));
    const int32_t first = batch->count;
    for (int32_t nth = 0; nth < count; nth++) {
        const int32_t i = batch->count++;
        batch->ix[i] = cell.ix;
        batch->nth[i] = nth;
        batch->look[i] = &SPECIES_LOOK[grass->species[index]];
        batch->length_m[i] = (float)grass->length_cm[index] * GRASS_M_PER_CM;
        batch->full_length_m[i] = (float)grass->max_length_cm[index] * GRASS_M_PER_CM;
        batch->lean_x[i] = sway.lean_rad.x;
        batch->lean_y[i] = sway.lean_rad.y;
        batch->rate_x[i] = sway.rate_rad_s.x;
        batch->rate_y[i] = sway.rate_rad_s.y;
        batch->way_x[i] = batch->way_y[i] = batch->lying[i] = 0;
    }
    if (grass->lying[index] > 0) {
        lay_down(grass, batch, cell, first);
    }
}

/* Which blades of a trodden tuft lie: their numbers are spread evenly over 0..1 from a place that
 * is the cell's own, and those below the share that lies are down. */
static void lay_down(const Grass *grass, BladeBatch *batch, GroundCell cell, int32_t first) {
    const int32_t index = ground_index(grass->grid, cell.ix, cell.iy);
    const float share = grass_lying_share(grass->lying[index]) * (1 + RISING_SHARE);
    const Vec2 way = grass_way(grass->lying_way[index]);
    const float start = hash_unit(cell.ix, cell.iy, LIES_SALT);
    for (int32_t i = first; i < batch->count; i++) {
        const float turn = start + (float)batch->nth[i] * GOLDEN_TURN;
        const float rank = turn - (float)(int32_t)turn;
        batch->way_x[i] = way.x;
        batch->way_y[i] = way.y;
        batch->lying[i] = clampf((share - rank) / RISING_SHARE, 0, 1);
    }
}

static void draw_batch(const Canvas *c, BladeBatch *batch) {
    StrokeBatch strokes;
    const bool is_side = is_side_view(c->frame);
    const float upright_light = is_side ? SIDE_UPRIGHT_LIGHT : UPRIGHT_LIGHT;
    shape_blades(batch, c->grass->seed, c->before_s, upright_light);
    bend_around(c, batch, upright_light);
    stand_on_ground(c, batch);
    if (is_side) {
        stand_in_side_view(c, batch);
    }
    lay_strokes(&strokes, batch, c->frame, c->grid);
    for (int32_t i = 0; i < batch->count; i++) {
        if (strokes.pieces[i] > 0 && !batch->is_out[i]) {
            draw_stroke(c->grid, batch, &strokes, i);
        }
    }
}

/* PERF: gcc vectorises this loop and the one in lay_strokes. With the walk of draw_stroke in fixed
 * point the blades of a meadow went from 1.25 to 0.57 ms per frame, the picture the same. */
static void shape_blades(BladeBatch *batch, uint32_t seed, float before_s, float upright_light) {
    const int32_t count = batch->count, iy = batch->iy;
    for (int32_t i = 0; i < count; i++) {
        const GrassShoots shoots = grass_shoots(batch->length_m[i], batch->full_length_m[i]);
        const GrassBlade blade =
            grass_blade(seed, (GroundCell){ batch->ix[i], iy }, batch->nth[i], shoots);
        const GrassSway sway = { { batch->lean_x[i], batch->lean_y[i] },
                                 { batch->rate_x[i], batch->rate_y[i] } };
        const Vec2 swaying = grass_blade_lean(&blade, sway, before_s);
        const Vec2 lies = {
            batch->way_x[i] * LYING_LEAN_RAD + blade.rest_lean_rad.x * LYING_DISORDER,
            batch->way_y[i] * LYING_LEAN_RAD + blade.rest_lean_rad.y * LYING_DISORDER
        };
        batch->foot_x[i] = blade.foot_m.x;
        batch->foot_y[i] = blade.foot_m.y;
        batch->width[i] = blade.width;
        batch->tone[i] = blade.tone;
        batch->blade_m[i] = blade.length_m;
        batch->straight[i] = batch->lying[i];
        set_shape(batch, i, vec2_lerp(swaying, lies, batch->lying[i]), upright_light);
    }
}

/* where the tip of blade i is that leans like this, and how bright it is */
static inline void set_shape(BladeBatch *batch, int32_t i, Vec2 lean, float upright_light) {
    const GrassTip tip = grass_tip(batch->blade_m[i], lean);
    const float upright = tip.up / (batch->blade_m[i] + SHORTEST_M);
    const float light = lerpf(LYING_LIGHT, upright_light, upright * upright);
    batch->bent_x[i] = lean.x;
    batch->bent_y[i] = lean.y;
    batch->tip_east[i] = tip.east;
    batch->tip_north[i] = tip.north;
    batch->tip_up[i] = tip.up;
    batch->brightness[i] = lerpf(DARKEST_BLADE, 1, batch->tone[i]) * light;
}

/* The tuft keeps clear of a body as a whole, but its blades stand and lean each in its own way:
 * those that would still pass through one are bent aside singly. A blade with its foot under the
 * body is bent at the foot. */
static void bend_around(const Canvas *c, BladeBatch *batch, float upright_light) {
    for (int32_t i = 0; i < batch->count; i++) {
        for (uint64_t left = batch->beside[i]; left != 0; left &= left - 1) {
            const GrassObstacle *o = &c->obstacles[__builtin_ctzll(left)];
            const Vec2 lean = { batch->bent_x[i], batch->bent_y[i] };
            const GrassRod rod = {
                { batch->foot_x[i], batch->foot_y[i] }, batch->blade_m[i], lean, lean
            };
            const Vec2 bent = grass_lean_beside(&rod, o);
            if (bent.x != lean.x || bent.y != lean.y) {
                set_shape(batch, i, bent, upright_light);
                batch->straight[i] = 1;
            }
        }
    }
}

static void stand_on_ground(const Canvas *c, BladeBatch *batch) {
    for (int32_t i = 0; i < batch->count; i++) {
        batch->ground_m[i] = terrain_height(c->terrain, batch->foot_x[i], batch->foot_y[i]);
        batch->down_rows[i] = 0;
        batch->flags[i] = 0;
        batch->is_out[i] = false;
    }
}

static bool is_side_view(const ViewFrame *f) {
    return f->row_per_y_m == 0;
}

/* The side view cuts the ground away in front of her and draws its surface along the bottom edge of
 * the cells that the height in the middle of each column falls in. A blade stands on that line, or
 * there would be sky or earth between them: one behind the cut on the surface of its own ground,
 * one in front of it on the line of the cut. */
static void stand_in_side_view(const Canvas *c, BladeBatch *batch) {
    const ViewFrame *f = c->frame;
    for (int32_t i = 0; i < batch->count; i++) {
        const float behind_m = batch->foot_y[i] - f->focus.y;
        const int32_t col = floor_to_i32((batch->foot_x[i] - f->origin.x) * f->cpm);
        const Vec3 ground = { view_column_x(f, col), fmaxf(batch->foot_y[i], f->focus.y), 0 };
        const float ground_m = terrain_height(c->terrain, ground.x, ground.y);
        const Vec3 foot = { batch->foot_x[i], batch->foot_y[i], ground_m };
        const float row = view_project(f, foot).row;
        batch->ground_m[i] = ground_m;
        batch->down_rows[i] = ((float)(floor_to_i32(row) + 1) - row) * FINE_SCALE;

        const SlabLook look = view_slab_look(f, foot, batch->tip_up[i]);
        batch->is_out[i] = look.slab == SLAB_OUT;
        batch->flags[i] = look.flags;
        const float faded =
            batch->brightness[i] * look.brightness / (1 + fmaxf(behind_m, 0) / SIDE_FADE_M);
        batch->brightness[i] = fmaxf(faded, SIDE_DARKEST);
    }
}

/* So many pieces that none covers more than a row and a column: the bend is steepest at the tip,
 * where the line moves twice as fast to the side as on average. */
static void lay_strokes(StrokeBatch *restrict strokes, const BladeBatch *restrict batch,
                        const ViewFrame *frame, const Grid *grid) {
    const ViewFrame f = *frame;
    const float grid_cols = (float)grid->cols, grid_rows = (float)grid->rows;
    const int32_t count = batch->count;
    for (int32_t i = 0; i < count; i++) {
        const float tip_up = batch->tip_up[i];
        const ScreenPos foot =
            view_project(&f, (Vec3){ batch->foot_x[i], batch->foot_y[i], batch->ground_m[i] });
        const float col = foot.col * FINE_SCALE, row = foot.row * FINE_SCALE + batch->down_rows[i];
        const float bend_cols = batch->tip_east[i] * f.cpm * FINE_SCALE;
        const float bend_rows = -batch->tip_north[i] * f.row_per_y_m * FINE_SCALE;
        const float climb_rows = -tip_up * f.row_per_z_m * FINE_SCALE;
        const float climb_depth_m = tip_up * f.depth_per_z_m;

        const float straight = batch->straight[i], curved = 1 - straight;
        const float rows_at_foot = fabsf(climb_rows + straight * bend_rows);
        const float rows_at_tip = fabsf(climb_rows + (1 + curved) * bend_rows);
        const float cols = (1 + curved) * fabsf(bend_cols);
        const float rows = rows_at_foot > rows_at_tip ? rows_at_foot : rows_at_tip;
        const int32_t pieces = 1 + (int32_t)(rows > cols ? rows : cols);
        const float per_piece = 1.0f / (float)pieces, per_piece_sq = per_piece * per_piece;

        const float reach_cols = fabsf(bend_cols);
        const float reach_rows = fabsf(climb_rows) + fabsf(bend_rows);
        const int32_t is_in_picture = (col + reach_cols >= 0) & (col - reach_cols < grid_cols) &
                                      (row + reach_rows >= 0) & (row - reach_rows < grid_rows);
        strokes->pieces[i] = is_in_picture ? pieces : 0;
        strokes->col[i] = fixed(col);
        strokes->row[i] = fixed(row);
        const float bend = curved * per_piece_sq, first = straight * per_piece + bend;
        strokes->bend_cols[i] = fixed(bend_cols * bend);
        strokes->bend_rows[i] = fixed(bend_rows * bend);
        strokes->piece_cols[i] = fixed(bend_cols * first);
        strokes->piece_rows[i] = fixed(climb_rows * per_piece + bend_rows * first);
        strokes->depth_m[i] = foot.depth_m;
        strokes->bend_depth_m[i] = batch->tip_north[i] * bend;
        strokes->piece_depth_m[i] = climb_depth_m * per_piece + batch->tip_north[i] * first;
        strokes->shade_step[i] = (int32_t)((1 - FOOT_BRIGHTNESS) * FULL_SHADE * per_piece);
    }
}

/* Zoomed far out the picture is wider than the awake ground: there the grass leans like the last
 * tufts that are awake, or its edge would be a line across the picture. */
static GroundCell nearest_awake(const Grass *grass, GroundCell cell) {
    const GroundRect rect = grass->sway_rect;
    cell.ix = cell.ix < rect.ix0 ? rect.ix0 : cell.ix >= rect.ix1 ? rect.ix1 - 1 : cell.ix;
    cell.iy = cell.iy < rect.iy0 ? rect.iy0 : cell.iy >= rect.iy1 ? rect.iy1 - 1 : cell.iy;
    return cell;
}

/* One glyph per piece, darker towards the foot. A figure cell takes it when nothing nearer is
 * there. */
static void draw_stroke(Grid *grid, const BladeBatch *batch, const StrokeBatch *strokes,
                        int32_t i) {
    const uint8_t *glyphs = batch->width[i] > BROAD_ABOVE ? BROAD : HAIR;
    const Rgb colour = rgb_scaled(batch->look[i]->colour, batch->brightness[i]);
    const uint8_t flags = batch->flags[i];
    const Fixed2 bend = { strokes->bend_cols[i], strokes->bend_rows[i] };
    const float bend_depth_m = strokes->bend_depth_m[i];
    Fixed2 at = { strokes->col[i], strokes->row[i] };
    Fixed2 piece = { strokes->piece_cols[i], strokes->piece_rows[i] };
    float piece_depth_m = strokes->piece_depth_m[i];
    float depth_m = strokes->depth_m[i] + piece_depth_m * 0.5f;
    int32_t shade = (int32_t)(FOOT_BRIGHTNESS * FULL_SHADE) + strokes->shade_step[i] / 2;
    for (int32_t left = strokes->pieces[i]; left > 0; left--) {
        const Fixed2 end = { at.col + piece.col, at.row + piece.row };
        const Fixed2 middle = { at.col + piece.col / 2, at.row + piece.row / 2 };
        const CellPos cell = { fixed_floor(middle.col), fixed_floor(middle.row) };
        const int32_t index = cell.col + cell.row * grid->cols;
        if (grid_contains(grid, cell) && depth_m < grid->depth_m[index] &&
            (!(flags & CELL_GHOST) || view_ghost_keeps(cell))) {
            const CellPos step = { fixed_floor(end.col) - fixed_floor(at.col),
                                   fixed_floor(end.row) - fixed_floor(at.row) };
            const int32_t row_part = middle.row & ((1 << FIXED_BITS) - 1);
            const uint8_t glyph = glyph_of_piece(glyphs, piece, step, row_part);
            grid->cells[index] = cell_glyph(glyph, shaded(colour, shade));
            grid->depth_m[index] = depth_m;
            grid->flags[index] = flags;
        }
        at = end;
        piece.col += 2 * bend.col;
        piece.row += 2 * bend.row;
        piece_depth_m += 2 * bend_depth_m;
        depth_m += piece_depth_m - bend_depth_m;
        shade += strokes->shade_step[i];
    }
}

static int32_t fixed(float v) {
    return (int32_t)(v * (float)(1 << FIXED_BITS));
}

/* gcc shifts a negative number arithmetically, so this rounds down on both sides of 0 */
static int32_t fixed_floor(int32_t v) {
    return v >> FIXED_BITS;
}

/* A slight lean is a run of uprights with a slant wherever the line changes column, and one that is
 * nearly flat is a run of flat strokes with a slant wherever it changes row, so it stays joined.
 * piece: what it covers; step: from the cell of its start to the cell of its end; row_part: how far
 * down the cell its middle is, in fixed point. */
static uint8_t glyph_of_piece(const uint8_t *glyphs, Fixed2 piece, CellPos step, int32_t row_part) {
    const bool is_flat = 2 * abs(piece.col) > FLAT_COLS_PER_2_ROWS * abs(piece.row);
    if (is_flat && step.row == 0) {
        return row_part < FLAT_LOW_FROM ? FLAT_MIDDLE : FLAT_LOW;
    }
    const int32_t across = is_flat ? (piece.col > 0 ? 1 : -1) : (step.col > 0) - (step.col < 0);
    return glyphs[1 + (piece.row > 0 ? -across : across)]; /* row > 0: it bends down */
}

static Rgb shaded(Rgb colour, int32_t shade) {
    return (Rgb){ (uint8_t)((uint32_t)(colour.r * shade) / FULL_SHADE),
                  (uint8_t)((uint32_t)(colour.g * shade) / FULL_SHADE),
                  (uint8_t)((uint32_t)(colour.b * shade) / FULL_SHADE) };
}
