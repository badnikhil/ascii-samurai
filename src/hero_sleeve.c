#include "hero_sleeve.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "flat_cloth.h"
#include "hero_dress.h"
#include "hero_shape.h"
#include "sleeve_arm.h"

#define COLS 40 /* round it, from above the arm down behind it, along the bag and up in front */
#define OVER_ROWS 11           /* over the shoulder, from the robe to the seam */
#define HANG_ROWS SLEEVE_RINGS /* from the seam to the opening */
#define LINING_ROWS 4
#define OUTER_ROWS (OVER_ROWS + HANG_ROWS - 1) /* the seam is in both */
#define ALL_ROWS (OUTER_ROWS + LINING_ROWS)
#define HALF_COLS (COLS / 2 + 1)
#define BY_HAND_M 0.036f
#define BAG_THICK_M 0.008f  /* half of it, at its lower edge */
#define BAG_ROUND_ARM 0.10f /* of its height over the arm: that stays by it, the rest hangs */
#define LAID_MPS 1.8f       /* on the sword and off it */
/* where about the seam lies in the cloth: above the arm from the middle of her front, and down
 * from her shoulder */
#define SEAM_ASIDE_M 0.36f
#define SEAM_DOWN_M 0.24f
#define SEWN_COLS (HALF_COLS / 2 + 1) /* from above the arm round to the front or the back */
/* cloth is pressed together more in the sleeve than over the shoulder: its signs are cut so much
 * larger there */
#define SIGNS_SHOULDER 1.15f
#define SIGNS_SLEEVE 0.82f
#define CUT_ASIDE 0.45f /* her arm is held out so far when the cloth is laid out */
/* what is kept out of the sleeve: how far off its middle, from how far on the wrong side it is
 * still fetched back */
#define CLEAR_ARM_M 0.095f
#define CLEAR_EDGE_M 0.075f
#define CLEAR_REACH_M 0.30f
#define CLEAR_FAR_M 0.90f /* from the middle of a sleeve nothing of it is so far */
#define LEANS_FROM \
    0.42f /* of the bag: the sides of the arm. What is higher would be carried into it */
#define CROOK_FREE 0.45f
#define CROOK_MOST 0.85f
/* A kimono sleeve is open only by the hand; below that its two sides are sewn together. */
#define OPEN_TO 0.10f /* of the bag's height */
#define SEWN_FROM 0.70f
#define SEWN_THICK_M 0.0035f
#define FOLDS 0.070f /* how far they swing, against the length of the bag */
/* folds round the arm, pulled from the shoulder: of an arm that hangs, and more in one held out */
#define SLANT_M 0.0030f
#define SLANT_HELD_M 0.0062f
#define SLANT_WAVE_M 0.13f
#define OVER_LONG_M 0.13f /* about, from the robe to the seam */
#define LINING_IN_M 0.006f
#define LINING_DEEP_M 0.014f /* from row to row */
#define LINING_CLOSES_M 0.080f

/* PERF: what the columns always are, worked out once, and side by side: so a ring is worked out
 * four columns at a time. That halved the time of the sleeves. */
typedef struct {
    float turn_sin[COLS], turn_cos[COLS]; /* round the arm, from above it */
    float hangs[COLS];                    /* 0 by the arm .. 1 at the lower edge of the bag */
    float flat[COLS], sewn[COLS]; /* 0..1: how far a side of the bag, how far below the opening */
    float swings[COLS];           /* how far folds swing it, against the lower edge */
    float wave_sin[COLS], wave_cos[COLS], slant_sin[COLS], slant_cos[COLS]; /* of its creases */
} Columns;
static Columns column;

static void set_columns(void);
static int32_t nearest_ring(const SleevePlace *place, Vec3 at, float *out_on, float *out_m2);
static void ring_points(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points);
typedef struct { /* of one ring: how deep, as a share of its radius, times the sine of its phase */
    float wave_sin, wave_cos, slant_sin, slant_cos;
} Creases;
static void fold_ring(const SleeveArm *arm, const SleeveRing *ring, float bag_m, float *aside);
static inline float wave_at(float turns);
static Creases creases_at(const SleeveArm *arm, const SleeveRing *ring);
static float slant_deep_m(const SleeveRing *ring);
static void keep_before_bow(Vec3 bend, float *aside, float *down, float *along);
static void put_over(const FormFrame *chest, int32_t side, const SleeveRing *seam, Vec3 *points);
static void crease_over(const SleeveRing *seam, Vec3 *points);
static void put_lining(const SleeveArm *arm, Vec3 *points);
static void lay_over_sword(const Drape *drape, float since_s, Vec3 *points);
static void set_places(void);
static void set_weave(const SleeveArm *arm, const Vec3 *points, int32_t side);
static int32_t half_col(int32_t half, int32_t nth);
static void lay_flat(const SleeveArm *arm, const Vec3 *points, int32_t half, Vec2 *flat);
static void guess_flat(const SleeveArm *arm, int32_t half, int32_t row, const Vec3 *net,
                       Vec2 *flat);

/* where the columns leave the robe; it never changes */
static ArmholePoint armhole[SIDE_COUNT][COLS];

static void set_columns(void) {
    for (int32_t col = 0; col < COLS; col++) {
        const float turn = TAU_F * (float)col / COLS, below = 0.5f - 0.5f * cosf(turn);
        const float hangs = shape_smooth(BAG_ROUND_ARM, 1, below);
        const float wave = 1.3f * sinf(turn + 0.6f), slant = 2 * turn + 0.5f;
        column.turn_sin[col] = sinf(turn);
        column.turn_cos[col] = cosf(turn);
        column.hangs[col] = hangs;
        column.flat[col] = shape_smooth(0.3f, 1, below);
        column.sewn[col] = shape_smooth(OPEN_TO, SEWN_FROM, hangs);
        column.swings[col] =
            hangs * lerpf(0.25f + 0.75f * hangs, 0.80f, shape_smooth(0.6f, 1, hangs));
        column.wave_sin[col] = sinf(wave);
        column.wave_cos[col] = cosf(wave);
        column.slant_sin[col] = sinf(slant);
        column.slant_cos[col] = cosf(slant);
    }
}

/* As it lies when her arm hangs down and the bag is spread out beside it. */
void hero_sleeve_cut(int32_t side) {
    assert(ALL_ROWS * COLS == SLEEVE_POINTS);
    set_columns();
    for (int32_t col = 0; col < COLS; col++) {
        armhole[side][col] = hero_dress_armhole(side, TAU_F * (float)col / COLS);
    }
    const float out = side_sign(side);
    const FormFrame chest = { { 0, 0, 0 }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { 0, 0, 0 } };
    SleeveArm arm = { .long_m =
                          (1 - SLEEVE_SEAM_ON_ARM) * UPPER_ARM_M + SLEEVE_CUFF_ON_ARM * FOREARM_M };
    arm.elbow = (1 - SLEEVE_SEAM_ON_ARM) * UPPER_ARM_M / arm.long_m;
    const Vec3 along = vec3_norm((Vec3){ 0, CUT_ASIDE * out, -1 });
    const Vec3 inwards = vec3_cross((Vec3){ out, 0, 0 }, along);
    const Vec3 seam = vec3_add((Vec3){ 0, out * HALF_SHOULDERS_M, STAND_SHOULDER_M },
                               vec3_scale(along, SLEEVE_SEAM_ON_ARM * UPPER_ARM_M));
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const float share = (float)row / (HANG_ROWS - 1);
        const float bag_m = 0.24f * shape_smooth(-0.05f, 0.4f, share);
        arm.ring[row] = (SleeveRing){ vec3_add(seam, vec3_scale(along, share * arm.long_m)),
                                      along,
                                      inwards,
                                      vec3_scale(inwards, bag_m),
                                      { 0, 0, 0 },
                                      share };
    }
    Vec3 points[ALL_ROWS * COLS];
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        ring_points(&arm, row, 0, points + (OVER_ROWS - 1 + row) * COLS);
    }
    put_over(&chest, side, &arm.ring[0], points);
    put_lining(&arm, points);
    const FormCut cut = { COLS, ALL_ROWS, true, STUFF_SLEEVE };
    form_cut(&cut, points);
    form_set_far(2, 2, ALL_ROWS);
    set_places();
    set_weave(&arm, points, side);
}

/* 0..1 from the robe to the opening; the lining goes on past 1 */
static void set_places(void) {
    Vec2 places[ALL_ROWS * (COLS + 1)];
    for (int32_t i = 0; i < ALL_ROWS * (COLS + 1); i++) {
        places[i] =
            (Vec2){ (float)(i % (COLS + 1)) / COLS, (float)(i / (COLS + 1)) / (OUTER_ROWS - 1) };
    }
    form_set_places(places);
}

/* The threads go on out of the robe over the shoulder into the sleeve: front and back of the left
 * one are each laid out flat; the right one is its mirror image. */
static void set_weave(const SleeveArm *arm, const Vec3 *points, int32_t side) {
    static Vec3 left[ALL_ROWS * (COLS + 1)];
    Vec3 weave[ALL_ROWS * (COLS + 1)];
    for (int32_t half = 0; half < 2 && side == SIDE_LEFT; half++) {
        Vec2 flat[ALL_ROWS * HALF_COLS];
        lay_flat(arm, points, half, flat);
        for (int32_t i = 0; i < ALL_ROWS * HALF_COLS; i++) {
            const int32_t nth = i % HALF_COLS, col = half ? COLS - nth : nth;
            left[col + i / HALF_COLS * (COLS + 1)] = hero_dress_weave(flat[i]);
        }
    }
    if (side == SIDE_LEFT) {
        form_set_weave(left);
        return;
    }
    for (int32_t i = 0; i < ALL_ROWS * (COLS + 1); i++) {
        const int32_t col = i % (COLS + 1);
        weave[i] = left[i - col + COLS - col];
        weave[i].x = 1 - weave[i].x;
    }
    form_set_weave(weave);
}

/* from above the arm to under it, on the one side of it or the other */
static int32_t half_col(int32_t half, int32_t nth) {
    return half ? (COLS - nth) % COLS : nth;
}

/* The edge at the robe lies where it does in the robe's cloth. Under the arm, where no cloth could
 * lie flat, it is not held: there a kimono is open. The lining goes on past the opening. */
static void lay_flat(const SleeveArm *arm, const Vec3 *points, int32_t half, Vec2 *flat) {
    Vec3 net[OUTER_ROWS * HALF_COLS];
    float larger[OUTER_ROWS];
    for (int32_t i = 0; i < OUTER_ROWS * HALF_COLS; i++) {
        net[i] = points[half_col(half, i % HALF_COLS) + i / HALF_COLS * COLS];
    }
    for (int32_t row = 0; row < OUTER_ROWS; row++) {
        larger[row] = lerpf(SIGNS_SHOULDER, SIGNS_SLEEVE,
                            shape_smooth(0.2f, 1.4f, (float)row / (OVER_ROWS - 1)));
        guess_flat(arm, half, row, net, flat + row * HALF_COLS);
    }
    flat_cloth_lay(&(FlatNet){ HALF_COLS, OUTER_ROWS, SEWN_COLS, net, larger }, flat);
    for (int32_t i = OUTER_ROWS * HALF_COLS; i < ALL_ROWS * HALF_COLS; i++) {
        const bool is_last = i / HALF_COLS == ALL_ROWS - 1; /* it goes in to the arm */
        const Vec2 on = { 0, is_last ? LINING_CLOSES_M : LINING_DEEP_M };
        flat[i] = vec2_add(flat[i - HALF_COLS], on);
    }
}

/* one row, roughly, to begin with: straight from the robe to the seam, then down */
static void guess_flat(const SleeveArm *arm, int32_t half, int32_t row, const Vec3 *net,
                       Vec2 *flat) {
    const float over = fminf((float)row / (OVER_ROWS - 1), 1);
    const float down_m = arm->long_m * fmaxf((float)(row - OVER_ROWS + 1) / (HANG_ROWS - 1), 0);
    const Vec3 *ring = net + (row < OVER_ROWS ? OVER_ROWS - 1 : row) * HALF_COLS;
    float aside_m = SEAM_ASIDE_M;
    for (int32_t nth = 0; nth < HALF_COLS; nth++) {
        const Vec2 robe = armhole[SIDE_LEFT][half_col(half, nth)].cloth_m;
        aside_m -= nth > 0 ? SIGNS_SLEEVE * vec3_len(vec3_sub(ring[nth], ring[nth - 1])) : 0;
        flat[nth] =
            (Vec2){ lerpf(robe.x, aside_m, over), lerpf(robe.y, SEAM_DOWN_M, over) + down_m };
    }
}

void hero_sleeve_put(FormFitting *fit, const Drape *drape, int32_t side, SleevePlace *out) {
    const FormFrame chest = { drape->pose->joint[JOINT_WAIST],
                              drape->pose->axes[TURNS_WITH_CHEST],
                              { 0, 0, STAND_WAIST_M } };
    SleeveArm arm = { .long_m = 0 };
    sleeve_arm_lay(drape, side, &arm);
    Vec3 points[ALL_ROWS * COLS];
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        ring_points(&arm, row, 0, points + (OVER_ROWS - 1 + row) * COLS);
    }
    put_over(&chest, side, &arm.ring[0], points);
    put_lining(&arm, points);
    if (side == SIDE_LEFT) {
        lay_over_sword(drape, arm.since_s, points);
    }
    form_put_points(fit, points);
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const SleeveRing *ring = &arm.ring[row];
        out->middle[row] = ring->middle;
        out->along[row] = ring->along;
        out->bag[row] = ring->bag;
        out->by_bag2[row] = 1 / fmaxf(vec3_dot(ring->bag, ring->bag), 1e-6f);
    }
}

Vec3 hero_sleeve_clear(const SleevePlace *place, Vec3 at, Vec3 before) {
    const Vec3 none = { 0, 0, 0 };
    const Vec3 far = vec3_sub(at, place->middle[HANG_ROWS / 2]);
    if (vec3_dot(far, far) > CLEAR_FAR_M * CLEAR_FAR_M) {
        return none;
    }
    float on, least_m2;
    const int32_t nearest = nearest_ring(place, at, &on, &least_m2);
    if (least_m2 >= CLEAR_REACH_M * CLEAR_REACH_M) {
        return none;
    }
    const Vec3 middle = place->middle[nearest], bag = place->bag[nearest];
    const Vec3 across = vec3_cross(place->along[nearest], bag);
    const float across_m = fmaxf(vec3_len(across), 1e-6f);
    const float side = vec3_dot(vec3_sub(before, middle), across);
    const Vec3 out = vec3_scale(across, copysignf(1 / across_m, side));
    const Vec3 off = vec3_sub(vec3_sub(at, middle), vec3_scale(bag, on));
    const float high_m = vec3_dot(off, out), clear_m = lerpf(CLEAR_ARM_M, CLEAR_EDGE_M, on);
    const float past_m2 = fmaxf(least_m2 - high_m * high_m, 0);
    /* back through the cloth, but not where it goes round the edge */
    const float back = shape_smooth(clear_m, 0.5f * clear_m, sqrtf(past_m2)) *
                       shape_smooth(-CLEAR_REACH_M, -0.8f * CLEAR_REACH_M, high_m);
    const float back_m = fmaxf(sqrtf(fmaxf(clear_m * clear_m - past_m2, 0)) - high_m, 0);
    const Vec3 goes = vec3_scale(out, back * back_m), now = vec3_add(off, goes);
    const float now_m = vec3_len(now); /* and out of what is left */
    return vec3_add(goes, vec3_scale(now, fmaxf(clear_m - now_m, 0) / fmaxf(now_m, 1e-3f)));
}

/* The ring whose bag passes nearest to `at`: how far down the bag, 0..1, and how far off, squared.
 */
static int32_t nearest_ring(const SleevePlace *place, Vec3 at, float *out_on, float *out_m2) {
    float share[HANG_ROWS], m2[HANG_ROWS];
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const Vec3 m = place->middle[row], bag = place->bag[row];
        const float x = at.x - m.x, y = at.y - m.y, z = at.z - m.z;
        const float on = (x * bag.x + y * bag.y + z * bag.z) * place->by_bag2[row];
        const float t = on > 0 ? (on < 1 ? on : 1) : 0;
        const float bx = x - bag.x * t, by = y - bag.y * t, bz = z - bag.z * t;
        share[row] = t;
        m2[row] = bx * bx + by * by + bz * bz;
    }
    int32_t nearest = 0;
    for (int32_t row = 1; row < HANG_ROWS; row++) {
        nearest = m2[row] < m2[nearest] ? row : nearest;
    }
    *out_on = share[nearest];
    *out_m2 = m2[nearest];
    return nearest;
}

/* Round the arm above, down both sides of the bag and round its lower edge. */
static void ring_points(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points) {
    const SleeveRing *ring = &arm->ring[row];
    const float radius_m =
        lerpf(SLEEVE_BY_SEAM_M, BY_HAND_M, shape_smooth(0.1f, 0.8f, ring->share)) - smaller_m;
    const Vec3 side = vec3_cross(ring->along, ring->down);
    const float bag_m = vec3_len(ring->bag), lower_m = vec3_dot(ring->bag, ring->down);
    const float leans_m = vec3_dot(ring->bag, side), trails_m = vec3_dot(ring->bag, ring->along);
    /* flat only where the bag hangs the way the ring looks */
    const float flat = shape_smooth(0.05f, 0.18f, lower_m - smaller_m);
    const float sewn_here = flat * shape_smooth(0.90f, 1, ring->share);
    const Creases creases = creases_at(arm, ring);
    const float thin_m = fminf(radius_m, BAG_THICK_M), sewn_m = SEWN_THICK_M - 0.4f * smaller_m;
    float aside[COLS], down[COLS], along[COLS];
    fold_ring(arm, ring, bag_m, aside);
    for (int32_t col = 0; col < COLS; col++) {
        const float sewn = sewn_here * column.sewn[col], thin = flat * column.flat[col];
        const float thick_m =
            lerpf(radius_m, lerpf(thin_m, sewn_m, sewn), thin > sewn ? thin : sewn);
        const float round =
            1 + creases.wave_sin * column.wave_cos[col] + creases.wave_cos * column.wave_sin[col] +
            creases.slant_sin * column.slant_cos[col] + creases.slant_cos * column.slant_sin[col];
        /* where the sides are sewn together the lining lies between them, fold in fold */
        const float left_m = bag_m - smaller_m * (1 - sewn);
        const float deep = column.hangs[col] * (left_m > 0 ? left_m : 0) / (bag_m + 1e-9f);
        const float t = (deep - LEANS_FROM) / (1 - LEANS_FROM), leans = t > 0 ? t : 0;
        aside[col] += round * thick_m * column.turn_sin[col] +
                      leans_m * leans * leans * (3 - 2 * leans); /* the lining in the same bow */
        down[col] = deep * lower_m - round * radius_m * column.turn_cos[col];
        along[col] = deep * trails_m * column.hangs[col]; /* by the arm the cloth stays round it */
    }
    keep_before_bow((Vec3){ vec3_dot(ring->bend, side), vec3_dot(ring->bend, ring->down),
                            vec3_dot(ring->bend, ring->along) },
                    aside, down, along);
    const Vec3 at = ring->middle, x = side, y = ring->down, z = ring->along;
    for (int32_t col = 0; col < COLS; col++) {
        points[col] = (Vec3){ at.x + x.x * aside[col] + y.x * down[col] + z.x * along[col],
                              at.y + x.y * aside[col] + y.y * down[col] + z.y * along[col],
                              at.z + x.z * aside[col] + y.z * down[col] + z.z * along[col] };
    }
}

/* In the crook of the elbow the rings lean towards each other: past the middle of the bow they
 * would change places and turn the cloth inside out. So nothing goes farther than close to it.
 * `bend` as the ring sees it: to its side, down, along. */
static void keep_before_bow(Vec3 bend, float *aside, float *down, float *along) {
    const float room = CROOK_MOST - CROOK_FREE;
    float share[COLS], most = 0;
    for (int32_t col = 0; col < COLS; col++) {
        share[col] = aside[col] * bend.x + down[col] * bend.y + along[col] * bend.z;
    }
    for (int32_t col = 0; col < COLS; col++) {
        most = share[col] > most ? share[col] : most;
    }
    for (int32_t col = 0; col < COLS && most >= CROOK_FREE; col++) {
        if (share[col] >= CROOK_FREE) {
            const float goes = CROOK_FREE + room * (1 - expf(-(share[col] - CROOK_FREE) / room));
            const float back = (goes - share[col]) / vec3_dot(bend, bend);
            aside[col] += back * bend.x;
            down[col] += back * bend.y;
            along[col] += back * bend.z;
        }
    }
}

/* PERF: a sine by the turn, to a thousandth; the sleeves ask for 3000 of them. The offset keeps the
 * number whole that is cut off. */
static inline float wave_at(float turns) {
    const float t = turns - (float)(int32_t)(turns + 1000.5f) + 1000;
    const float bow = 8 * t - 16 * t * fabsf(t);
    return bow + 0.225f * (bow * fabsf(bow) - bow);
}

/* The bag hangs in long folds, straight down: across them the cloth swings to one side and the
 * other, not at all by the arm and most at its lower edge. */
static void fold_ring(const SleeveArm *arm, const SleeveRing *ring, float bag_m, float *aside) {
    const float down_arm = -ring->along.z; /* 1 an arm that hangs, 0 a level one, -1 one held up */
    const float on_arm_m =
        (ring->share - arm->elbow) * arm->long_m * sqrtf(fmaxf(1 - down_arm * down_arm, 0));
    for (int32_t col = 0; col < COLS; col++) {
        const float across_m = on_arm_m - column.hangs[col] * bag_m * down_arm;
        aside[col] =
            FOLDS * bag_m * column.swings[col] *
            (wave_at(across_m / 0.120f + 0.11f) + 0.25f * wave_at(across_m / 0.079f + 0.33f));
    }
}

/* Round the arm the cloth is creased where the elbow bends it, and pushed together where it has
 * slid down; from the shoulder folds run slantwise round it. */
static Creases creases_at(const SleeveArm *arm, const SleeveRing *ring) {
    const float off_elbow = (ring->share - arm->elbow) * arm->long_m;
    const float by_elbow = arm->bent * shape_bell(off_elbow, 0.055f);
    const float on_fore = arm->gathered * shape_smooth(0, 0.05f, off_elbow);
    const float wave_m = 0.0065f * fmaxf(by_elbow, on_fore), wave = TAU_F * off_elbow / 0.052f;
    const float slant = TAU_F * ring->share * arm->long_m / SLANT_WAVE_M;
    const float slant_m = slant_deep_m(ring);
    return (Creases){ wave_m / SLEEVE_BY_SEAM_M * sinf(wave),
                      wave_m / SLEEVE_BY_SEAM_M * cosf(wave),
                      slant_m / SLEEVE_BY_SEAM_M * sinf(slant),
                      slant_m / SLEEVE_BY_SEAM_M * cosf(slant) };
}

static float slant_deep_m(const SleeveRing *ring) {
    return lerpf(SLANT_M, SLANT_HELD_M, shape_smooth(0.8f, 0.2f, fabsf(ring->along.z)));
}

/* From the robe over her shoulder to the seam: each column leaves the robe along its cloth and
 * comes to the seam along the arm. */
static void put_over(const FormFrame *chest, int32_t side, const SleeveRing *seam, Vec3 *points) {
    const Vec3 *last = points + (OVER_ROWS - 1) * COLS;
    for (int32_t col = 0; col < COLS; col++) {
        const ArmholePoint from = armhole[side][col];
        const Vec3 at = form_frame_point(chest, from.at);
        const float way_m = 0.40f * vec3_len(vec3_sub(last[col], at));
        const Vec3 leaves =
            vec3_add(at, vec3_scale(body_axes_vector(&chest->axes, from.in), way_m));
        const Vec3 comes = vec3_sub(last[col], vec3_scale(seam->along, way_m));
        for (int32_t row = 0; row < OVER_ROWS - 1; row++) {
            const float t = (float)row / (OVER_ROWS - 1);
            points[col + row * COLS] = vec3_lerp(
                vec3_lerp(vec3_lerp(at, leaves, t), vec3_lerp(leaves, comes, t), t),
                vec3_lerp(vec3_lerp(leaves, comes, t), vec3_lerp(comes, last[col], t), t), t);
        }
    }
    crease_over(seam, points);
}

/* The slanting folds of the arm begin on her shoulder. */
static void crease_over(const SleeveRing *seam, Vec3 *points) {
    for (int32_t row = 1; row < OVER_ROWS - 1; row++) {
        const float t = (float)row / (OVER_ROWS - 1);
        const float before = TAU_F * (t - 1) * OVER_LONG_M / SLANT_WAVE_M;
        const float deep_m = slant_deep_m(seam) * shape_smooth(0.2f, 0.9f, t);
        const float by_sin = deep_m * sinf(before), by_cos = deep_m * cosf(before);
        Vec3 *ring = points + row * COLS;
        Vec3 middle = { 0, 0, 0 };
        for (int32_t col = 0; col < COLS; col++) {
            middle = vec3_add(middle, vec3_scale(ring[col], 1.0f / COLS));
        }
        for (int32_t col = 0; col < COLS; col++) {
            const Vec3 out = vec3_norm(vec3_sub(ring[col], middle));
            const float out_m = by_sin * column.slant_cos[col] + by_cos * column.slant_sin[col];
            ring[col] = vec3_add(ring[col], vec3_scale(out, out_m));
        }
    }
}

/* its inside, up from the opening to where it closes round the arm */
static void put_lining(const SleeveArm *arm, Vec3 *points) {
    for (int32_t i = 0; i < LINING_ROWS; i++) {
        Vec3 *ring = points + (OUTER_ROWS + i) * COLS;
        const int32_t row = HANG_ROWS - 1 - i;
        ring_points(arm, row, LINING_IN_M, ring);
        for (int32_t col = 0; col < COLS && i == LINING_ROWS - 1; col++) {
            ring[col] = vec3_lerp(arm->ring[row].middle, ring[col], 0.02f);
        }
    }
}

/* What hangs lies over the sword she wears; round the arm it stays. */
static void lay_over_sword(const Drape *drape, float since_s, Vec3 *points) {
    const float most_m = LAID_MPS * since_s;
    float *was_m = drape->sleeves ? drape->sleeves->off_sword_m : NULL;
    const Vec3 out = drape->pose->axes[TURNS_WITH_PELVIS].left;
    const int32_t first = (OVER_ROWS - 1) * COLS;
    float way_m[ALL_ROWS * COLS];
    hero_katana_clear_all(drape->katana, points + first, ALL_ROWS * COLS - first, out,
                          DRAPE_OFF_SWORD_M, way_m + first);
    for (int32_t i = first; i < ALL_ROWS * COLS; i++) {
        const float hangs = column.hangs[i % COLS];
        if (hangs > 0) {
            float goes_m = 0.9f * hangs * fminf(way_m[i], DRAPE_OFF_SWORD_MOST_M);
            if (since_s >= 0) {
                goes_m = was_m[i] + clampf(goes_m - was_m[i], -most_m, most_m);
            }
            if (was_m) {
                was_m[i] = goes_m;
            }
            points[i] = vec3_add(points[i], vec3_scale(out, goes_m));
        }
    }
}
