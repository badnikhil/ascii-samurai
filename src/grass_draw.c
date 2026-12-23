#include "grass_draw.h"

#include "clock.h"
#include "grass_blade.h"
#include "grass_strokes.h"
#include "grass_trail.h"
#include "grass_wake.h"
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
#define BLADES_PER_COVER (GRASS_CELL_BLADES / 255.0f) /* of the 255 steps of the cover */
#define ROW_PART 256 /* cells of a row that are counted at a time */

static const SpeciesLook SPECIES_LOOK[GRASS_SPECIES_COUNT] = {
    [GRASS_ZOYSIA] = { { 76, 158, 62 }, 2 }, /* short, but twenty times the shoots */
    [GRASS_IMPERATA] = { { 88, BRIGHTEST_COLOUR, 66 }, 1 },
};

/* How a shoot lies that was trodden flat, and how much of its own droop it keeps. The shoots of a
 * tuft rise one after the other, each over the time in which this share of them does. */
#define LYING_LEAN_RAD 1.3f
#define LYING_DISORDER 0.5f
#define RISING_SHARE 0.25f
#define LIES_SALT 0x6c696573u
/* A trail lies low between tufts that stand, and those before it would hide it from both views. So
 * more of its blades are drawn, this many times the share that lies, and the flat ones are seen
 * through what stands less than this before them. */
#define TRAIL_BLADES 2.0f
#define TRAIL_SEEN_THROUGH_M 1.2f
/* the side view sees a trail edge-on, a hand high under the grass behind it, and shows so many
 * times more of it down than there is */
#define SIDE_TRAIL 1.7f
#define GOLDEN_TURN 0.618034f /* its multiples spread evenly over a turn */

#define KINKED_RAD 0.2f /* a blade that is pushed aside by this is bent at its foot alone */

typedef struct { /* what a draw call reads and writes */
    const Grass *grass;
    const Terrain *terrain;
    const ViewFrame *frame;
    Grid *grid;     /* the figure grid: a blade is a line of its small cells */
    float before_s; /* how long before the state of the sway the picture is */
    GrassWake wakes[GRASS_MAX_OBSTACLES]; /* of the obstacles */
} Canvas;

static Canvas canvas_of(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out);
static GroundRect cells_in_sight(const Canvas *c);
static void draw_row(const Canvas *c, GroundRect rect, int32_t iy, float share);
static void empty_batch(BladeBatch *batch);
static void count_blades(const Canvas *c, GroundCell west, int32_t cells, float share,
                         int32_t out_counts[ROW_PART]);
static float share_down(const Canvas *c, GroundCell cell);
static float share_at_zoom(float cpm);
static float side_share(const ViewFrame *frame, float y);
static void add_tuft(const Grass *grass, BladeBatch *batch, GroundCell cell, int32_t count);
static GroundCell nearest_awake(const Grass *grass, GroundCell cell);
static void draw_batch(const Canvas *c, BladeBatch *batch);
static void shape_blades(BladeBatch *batch, uint32_t seed, float before_s, float upright_light);
static inline void set_shape(BladeBatch *batch, int32_t i, Vec2 lean, float upright_light);
static void lay_down(const Canvas *c, BladeBatch *batch, float upright_light);
static void bend_around(const Canvas *c, BladeBatch *batch, float upright_light);
static void stand_on_ground(const Canvas *c, BladeBatch *batch);
static bool is_side_view(const ViewFrame *f);
static void stand_in_side_view(const Canvas *c, BladeBatch *batch);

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
        c.wakes[i] = grass_wake_of(grass, i, c.before_s);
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
    const uint64_t beside_row = grass_wakes_beside_row(c->wakes, c->grass->obstacle_count, iy);
    BladeBatch batch;
    batch.iy = iy;
    empty_batch(&batch);
    for (int32_t west = rect.ix0; west < rect.ix1; west += ROW_PART) {
        const int32_t cells = rect.ix1 - west < ROW_PART ? rect.ix1 - west : ROW_PART;
        int32_t counts[ROW_PART];
        count_blades(c, (GroundCell){ west, iy }, cells, share, counts);
        for (int32_t col = 0; col < cells; col++) {
            if (batch.count > BATCH_BLADES - GRASS_CELL_BLADES) {
                draw_batch(c, &batch);
                empty_batch(&batch);
            }
            if (counts[col] > 0) {
                const GroundCell cell = { west + col, iy };
                batch.beside |= grass_wakes_beside(c->wakes, cell, beside_row);
                add_tuft(c->grass, &batch, cell, counts[col]);
            }
        }
    }
    draw_batch(c, &batch);
}

static void empty_batch(BladeBatch *batch) {
    batch->count = 0;
    batch->has_lying = false;
    batch->beside = 0;
}

/* The share decides how many blades of a tuft are drawn, always the first ones, and the cell's own
 * hash rounds it. So a blade does not depend on where the camera is, only on the zoom, and in the
 * side view on how far its row is from the cut. */
static void count_blades(const Canvas *c, GroundCell west, int32_t cells, float share,
                         int32_t out_counts[ROW_PART]) {
    const Grass *grass = c->grass;
    const int32_t first = ground_index(grass->grid, west.ix, west.iy);
    float rounding[ROW_PART], shares[ROW_PART];
    for (int32_t col = 0; col < cells; col++) {
        rounding[col] = hash_unit(west.ix + col, west.iy, SHARE_SALT);
        shares[col] = share;
    }
    /* PERF: apart from the loop below, which is faster without this choice: all the blades seen at
     * 4 cells per metre go from 1.66 to 1.57 ms */
    for (int32_t col = 0; col < cells; col++) {
        if (grass->lying[first + col] > 0) {
            const GroundCell cell = { west.ix + col, west.iy };
            shares[col] = fmaxf(share, TRAIL_BLADES * share_down(c, cell));
        }
    }
    for (int32_t col = 0; col < cells; col++) {
        const float share_here = shares[col] * SPECIES_LOOK[grass->species[first + col]].share;
        const float per_cover = share_here < 1 ? share_here * BLADES_PER_COVER : BLADES_PER_COVER;
        const float left = (float)(UINT8_MAX - grass->wear[first + col]) * (1.0f / UINT8_MAX);
        const float cover = (float)grass->cover[first + col] * left;
        out_counts[col] = (int32_t)(per_cover * cover + rounding[col]);
    }
}

/* how much of a tuft lies in the picture */
static float share_down(const Canvas *c, GroundCell cell) {
    const Grass *grass = c->grass;
    const uint8_t level = grass->lying[ground_index(grass->grid, cell.ix, cell.iy)];
    const GrassTrodden *mark = &grass->trodden[grass_mark_index(cell)];
    const float share = grass_share_down(level, mark, grass->step, c->before_s * SIM_HZ);
    return is_side_view(c->frame) ? SIDE_TRAIL * share : share;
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
    batch->has_lying |= grass->lying[index] > 0;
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
    }
}

static void draw_batch(const Canvas *c, BladeBatch *batch) {
    const bool is_side = is_side_view(c->frame);
    const float upright_light = is_side ? SIDE_UPRIGHT_LIGHT : UPRIGHT_LIGHT;
    shape_blades(batch, c->grass->seed, c->before_s, upright_light);
    if (batch->has_lying) {
        lay_down(c, batch, upright_light);
    }
    if (batch->beside != 0) {
        bend_around(c, batch, upright_light);
    }
    stand_on_ground(c, batch);
    if (is_side) {
        stand_in_side_view(c, batch);
    }
    grass_draw_strokes(batch, c->frame, c->grid);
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
        batch->foot_x[i] = blade.foot_m.x;
        batch->foot_y[i] = blade.foot_m.y;
        batch->width[i] = blade.width;
        batch->tone[i] = blade.tone;
        batch->blade_m[i] = blade.length_m;
        batch->rest_x[i] = blade.rest_lean_rad.x;
        batch->rest_y[i] = blade.rest_lean_rad.y;
        batch->straight[i] = 0;
        batch->seen_through_m[i] = 0;
        set_shape(batch, i, grass_blade_lean(&blade, sway, before_s), upright_light);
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

/* Which blades of a trodden tuft lie: their numbers are spread evenly over 0..1 from a place that
 * is the cell's own, and those below the share that lies are down. The side view sees the trail
 * edge-on, a hand high under the grass behind it, and shows more of it down than there is: after
 * one walk 6 in 10 for 4. */
static void lay_down(const Canvas *c, BladeBatch *batch, float upright_light) {
    const Grass *grass = c->grass;
    for (int32_t i = 0; i < batch->count; i++) {
        const GroundCell cell = { batch->ix[i], batch->iy };
        const int32_t index = ground_index(grass->grid, cell.ix, cell.iy);
        if (grass->lying[index] == 0) {
            continue;
        }
        const float share = share_down(c, cell);
        const float turn =
            hash_unit(cell.ix, cell.iy, LIES_SALT) + (float)batch->nth[i] * GOLDEN_TURN;
        const float rank = turn - (float)(int32_t)turn;
        const float lying = clampf((share * (1 + RISING_SHARE) - rank) / RISING_SHARE, 0, 1);
        const Vec2 rest = { batch->rest_x[i], batch->rest_y[i] };
        const Vec2 lies = vec2_add(vec2_scale(grass_way(grass->lying_way[index]), LYING_LEAN_RAD),
                                   vec2_scale(rest, LYING_DISORDER));
        const Vec2 sways = { batch->bent_x[i], batch->bent_y[i] };
        batch->straight[i] = lying;
        batch->seen_through_m[i] = lying * TRAIL_SEEN_THROUGH_M;
        set_shape(batch, i, vec2_lerp(sways, lies, lying), upright_light);
    }
}

/* The tuft keeps clear of a body as a whole, but its blades stand and lean each in its own way:
 * those that would still pass through one are bent aside singly, and swing back singly. A blade
 * with its foot under the body is bent at the foot.
 * PERF: most blades of a batch are out of reach of most bodies beside it. Grass with 30 stones
 * lying in it 7.8 -> 1.4 ms, with 30 that move 8.8 -> 2.0 ms. */
static void bend_around(const Canvas *c, BladeBatch *batch, float upright_light) {
    for (int32_t i = 0; i < batch->count; i++) {
        const Vec2 lean = { batch->bent_x[i], batch->bent_y[i] };
        GrassRod rod = { { batch->foot_x[i], batch->foot_y[i] }, batch->blade_m[i], lean, lean };
        const uint64_t in_reach = grass_wakes_in_reach(c->wakes, &rod, batch->beside);
        for (uint64_t left = in_reach; left != 0; left &= left - 1) {
            const GrassWake *wake = &c->wakes[__builtin_ctzll(left)];
            rod.lean_rad = grass_lean_in_wake(wake, &rod, batch->full_length_m[i]);
        }
        for (uint64_t left = in_reach; left != 0; left &= left - 1) {
            rod.from_rad = rod.lean_rad;
            rod.lean_rad = grass_lean_beside(&rod, &c->wakes[__builtin_ctzll(left)].now);
        }
        if (rod.lean_rad.x != lean.x || rod.lean_rad.y != lean.y) {
            const float moved_rad = vec2_len(vec2_sub(rod.lean_rad, lean));
            set_shape(batch, i, rod.lean_rad, upright_light);
            batch->straight[i] = fmaxf(batch->straight[i], fminf(moved_rad / KINKED_RAD, 1));
        }
    }
}

static void stand_on_ground(const Canvas *c, BladeBatch *batch) {
    for (int32_t i = 0; i < batch->count; i++) {
        batch->ground_m[i] = terrain_height(c->terrain, batch->foot_x[i], batch->foot_y[i]);
        batch->flags[i] = 0;
        batch->is_out[i] = batch->is_mat[i] = false;
    }
}

static bool is_side_view(const ViewFrame *f) {
    return f->row_per_y_m == 0;
}

/* The side view cuts the ground away in front of her: a blade there stands on the line of the cut,
 * not on ground that is not drawn. */
static void stand_in_side_view(const Canvas *c, BladeBatch *batch) {
    const ViewFrame *f = c->frame;
    for (int32_t i = 0; i < batch->count; i++) {
        const float behind_m = batch->foot_y[i] - f->focus.y;
        const float ground_m =
            terrain_height(c->terrain, batch->foot_x[i], fmaxf(batch->foot_y[i], f->focus.y));
        const Vec3 foot = { batch->foot_x[i], batch->foot_y[i], ground_m };
        batch->ground_m[i] = ground_m;

        const SlabLook look = view_slab_look(f, foot, batch->tip_up[i]);
        batch->is_out[i] = look.slab == SLAB_OUT;
        batch->is_mat[i] = batch->seen_through_m[i] > 0;
        batch->flags[i] = look.flags;
        const float faded =
            batch->brightness[i] * look.brightness / (1 + fmaxf(behind_m, 0) / SIDE_FADE_M);
        batch->brightness[i] = fmaxf(faded, SIDE_DARKEST);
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
