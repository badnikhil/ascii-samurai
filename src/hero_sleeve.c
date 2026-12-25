#include "hero_sleeve.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "flat_cloth.h"
#include "hero_dress.h"
#include "hero_shape.h"

#define COLS 40 /* round it, from above the arm down behind it, along the bag and up in front */
#define OVER_ROWS 11           /* over the shoulder, from the robe to the seam */
#define HANG_ROWS SLEEVE_RINGS /* from the seam to the opening */
#define LINING_ROWS 4
#define OUTER_ROWS (OVER_ROWS + HANG_ROWS - 1) /* the seam is in both */
#define ALL_ROWS (OUTER_ROWS + LINING_ROWS)
#define HALF_COLS (COLS / 2 + 1)
#define ARM_POINTS 5
#define HEM_POINTS 8

#define SEAM_ON_ARM 0.46f /* of the upper arm: a kimono's shoulder falls that far */
#define SEAM_FALLS_M 0.012f
#define BY_SEAM_M 0.058f /* its radius round the arm, at the seam and at the hand */
#define BY_HAND_M 0.044f
#define CUFF_ON_ARM 0.97f  /* of the forearm: where it opens */
#define CUFF_FALLEN 0.80f  /* and out of an arm that is held up, down which it slides */
#define BAG_THICK_M 0.013f /* half of it, at its lower edge */
#define BAG_LONG 0.94f     /* of the net of the cloth */
#define BAG_CORNER 0.58f   /* the lower corner at the hand is round: so much is left there */
#define BAG_ROUND_FROM 0.62f
#define BAG_WIDEST_M 0.60f
#define BAG_HANGING_M 0.19f
#define BAG_ROUND_ARM 0.10f /* of its height over the arm: that stays by it, the rest hangs */
/* a cut flings the net of the cloth up over her arm; drawn so it stands there like a board */
#define BAG_FLIES_UP 0.3f
#define RING_TURNS_RAD 0.20f /* round the arm, against the next one */
#define SEAM_TURNS_RAD 1.4f  /* against the armhole */
#define WOUND_RAD 3.8f       /* from where it hangs */
#define OVER_TOP_RAD 3.4f    /* half a turn and a little, or it would not know which way */
#define ARMHOLE_HOLDS 0.3f
#define TURNS_MPS 1.5f /* its lower edge, round the arm */
#define RESTS_RADPS 6.0f
#define BLOWN_MPS 1.9f
#define LAID_MPS 1.8f /* on the sword and off it */
#define FORGETS_S 0.1
#define TRUNK_ROUND_M 0.125f
#define BAG_TRAILS_M 0.20f
#define EVEN_ROWS 7  /* to either side */
#define TWIST_ROWS 3 /* to either side */
#define TWIST_GATHERS 0.6f
#define BAG_FIRM_M 0.10f /* a bag shorter than that does not say where down is */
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
#define ELBOW_BOW 0.05f
#define BAG_PASSES 2
/* what is kept out of the sleeve: how far off its middle, from how far on the wrong side it is
 * still fetched back */
#define CLEAR_ARM_M 0.095f
#define CLEAR_EDGE_M 0.075f
#define CLEAR_REACH_M 0.30f
#define CLEAR_FAR_M 0.90f /* from the middle of a sleeve nothing of it is so far */
#define LEANS_FROM \
    0.42f /* of the bag: the sides of the arm. What is higher would be carried into it */
#define CROOK_CATCHES 0.8f
#define CROOK_FREE 0.45f
#define CROOK_MOST 0.85f
#define BAG_OFF_ARM 0.55f /* of how far it trails along the arm: so far from it at least */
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

typedef struct {              /* one ring of the sleeve where it is on the arm */
    Vec3 middle, along, down; /* down: unit, square to the arm, where it hangs */
    Vec3 bag;                 /* from the middle to the lower edge */
    Vec3 bend;                /* 1/m: towards the middle of the bow that the arm makes here */
    float share;              /* 0 at the seam .. 1 at the opening */
} Ring;

typedef struct {
    Ring ring[HANG_ROWS];
    float long_m;   /* of the sleeve, as sewn */
    float elbow;    /* its share */
    float bent;     /* 0 a straight arm .. 1 a folded one */
    float gathered; /* 0..1: how far it has slid down an arm held up */
    float since_s;  /* recalls_s */
} SleeveArm;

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
static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm);
static void keep_off_trunk(Vec3 pelvis, Vec3 waist, Ring *ring);
static void find_bends(SleeveArm *arm);
static void hang_bag(const Drape *drape, int32_t side, float straight, SleeveArm *arm);
static Vec3 out_of_crook(const SleeveArm *arm, const Ring *ring, Vec3 off);
static float trails_most_m(const SleeveArm *arm, float share);
static void ease_bag(float straight, Vec3 *bag, int32_t count);
static void find_turns(const BodyAxes *chest, int32_t side, SleeveMemory *memory, SleeveArm *arm);
static void even_out(SleeveArm *arm);
static float twisted(const float *turns, int32_t row);
static float recalls_s(SleeveMemory *memory, int32_t side);
/* PERF: remainderf(turn, TAU_F) in a tenth of its time. Exactly half a turn stays what it is, as
 * there: the cloth as it was cut lies just so. */
static inline float half_turns(float turn) {
    const int32_t whole = (int32_t)(fabsf(turn) / TAU_F + 0.49999f);
    return turn - copysignf(TAU_F * (float)whole, turn);
}
static void find_rest(const Vec3 *under, const Vec3 *aside, float since_s, float *was, float *rest);
static float follows(float turn, float to, float rest, float most_rad);
static Vec3 under_arm(const BodyAxes *chest, int32_t side, Vec3 along);
static Vec3 turned_with(Vec3 was, Vec3 is, Vec3 v);
static void lead_bag(Ring *ring, Vec3 *was, float most_m);
static float evenly(const Vec3 *way, int32_t count, float share);
static void ring_points(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points);
typedef struct { /* of one ring: how deep, as a share of its radius, times the sine of its phase */
    float wave_sin, wave_cos, slant_sin, slant_cos;
} Creases;
static void fold_ring(const SleeveArm *arm, const Ring *ring, float bag_m, float *aside);
static inline float wave_at(float turns);
static Creases creases_at(const SleeveArm *arm, const Ring *ring);
static float slant_deep_m(const Ring *ring);
static void keep_before_bow(Vec3 bend, float *aside, float *down, float *along);
static void put_over(const FormFrame *chest, int32_t side, const Ring *seam, Vec3 *points);
static void crease_over(const Ring *seam, Vec3 *points);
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
    SleeveArm arm = { .long_m = (1 - SEAM_ON_ARM) * UPPER_ARM_M + CUFF_ON_ARM * FOREARM_M };
    arm.elbow = (1 - SEAM_ON_ARM) * UPPER_ARM_M / arm.long_m;
    const Vec3 along = vec3_norm((Vec3){ 0, CUT_ASIDE * out, -1 });
    const Vec3 inwards = vec3_cross((Vec3){ out, 0, 0 }, along);
    const Vec3 seam = vec3_add((Vec3){ 0, out * HALF_SHOULDERS_M, STAND_SHOULDER_M },
                               vec3_scale(along, SEAM_ON_ARM * UPPER_ARM_M));
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const float share = (float)row / (HANG_ROWS - 1);
        const float bag_m = 0.24f * shape_smooth(-0.05f, 0.4f, share);
        arm.ring[row] = (Ring){ vec3_add(seam, vec3_scale(along, share * arm.long_m)),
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
    arm.since_s = recalls_s(drape->sleeves, side);
    lay_arm(drape, side, &arm);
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
        const Ring *ring = &arm.ring[row];
        out->middle[row] = ring->middle;
        out->along[row] = ring->along;
        out->bag[row] = ring->bag;
        out->by_bag2[row] = 1 / fmaxf(vec3_dot(ring->bag, ring->bag), 1e-6f);
    }
}

Vec3 hero_sleeve_clear(const SleevePlace *place, Vec3 at, Vec3 before) {
    const Vec3 none = { 0, 0, 0 };
    float share[HANG_ROWS], m2[HANG_ROWS];
    const Vec3 far = vec3_sub(at, place->middle[HANG_ROWS / 2]);
    if (vec3_dot(far, far) > CLEAR_FAR_M * CLEAR_FAR_M) {
        return none;
    }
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
    const float least_m2 = m2[nearest];
    if (least_m2 >= CLEAR_REACH_M * CLEAR_REACH_M) {
        return none;
    }
    const Vec3 middle = place->middle[nearest], bag = place->bag[nearest];
    const Vec3 across = vec3_cross(place->along[nearest], bag);
    const float across_m = fmaxf(vec3_len(across), 1e-6f);
    const float side = vec3_dot(vec3_sub(before, middle), across);
    const Vec3 out = vec3_scale(across, copysignf(1 / across_m, side));
    const Vec3 off = vec3_sub(vec3_sub(at, middle), vec3_scale(bag, share[nearest]));
    const float high_m = vec3_dot(off, out),
                clear_m = lerpf(CLEAR_ARM_M, CLEAR_EDGE_M, share[nearest]);
    const float past_m2 = fmaxf(least_m2 - high_m * high_m, 0);
    /* back through the cloth, but not where it goes round the edge */
    const float back = shape_smooth(clear_m, 0.5f * clear_m, sqrtf(past_m2)) *
                       shape_smooth(-CLEAR_REACH_M, -0.8f * CLEAR_REACH_M, high_m);
    const float back_m = fmaxf(sqrtf(fmaxf(clear_m * clear_m - past_m2, 0)) - high_m, 0);
    const Vec3 goes = vec3_scale(out, back * back_m), now = vec3_add(off, goes);
    const float now_m = vec3_len(now); /* and out of what is left */
    return vec3_add(goes, vec3_scale(now, fmaxf(clear_m - now_m, 0) / fmaxf(now_m, 1e-3f)));
}

static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm) {
    const Vec3 *joint = drape->pose->joint;
    const BodyAxes *chest = &drape->pose->axes[TURNS_WITH_CHEST];
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], elbow = joint[JOINT_ELBOW + side];
    const Vec3 wrist = drape->wrist[side];
    const Vec3 upper = vec3_norm(vec3_sub(elbow, shoulder)),
               fore = vec3_norm(vec3_sub(wrist, elbow));
    const float straight = vec3_dot(upper, fore);
    arm->gathered = shape_smooth(0.35f, 0.90f, fore.z);
    arm->bent = shape_smooth(0.9f, -0.2f, straight);
    arm->long_m = (1 - SEAM_ON_ARM) * UPPER_ARM_M + CUFF_ON_ARM * FOREARM_M;
    arm->elbow = (1 - SEAM_ON_ARM) * UPPER_ARM_M / arm->long_m;
    const float cuff = lerpf(CUFF_ON_ARM, CUFF_FALLEN, arm->gathered);
    const Vec3 falls = vec3_scale(chest->up, -SEAM_FALLS_M);
    const Vec3 over = vec3_lerp(shoulder, elbow, 0.5f + 0.5f * SEAM_ON_ARM);
    const Vec3 under = vec3_lerp(elbow, wrist, 0.5f * cuff);
    /* cloth goes round the elbow in a bow */
    const Vec3 round = vec3_lerp(elbow, vec3_lerp(over, under, 0.5f), ELBOW_BOW);
    const Vec3 way[ARM_POINTS] = { vec3_add(vec3_lerp(shoulder, elbow, SEAM_ON_ARM), falls), over,
                                   round, under, vec3_lerp(elbow, wrist, cuff) };
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        Ring *ring = &arm->ring[row];
        ring->share = (float)row / (HANG_ROWS - 1);
        const float on_way = evenly(way, ARM_POINTS, ring->share);
        ring->middle = shape_way(way, ARM_POINTS, on_way);
        ring->along = vec3_norm(vec3_sub(shape_way(way, ARM_POINTS, fminf(on_way + 0.10f, 1)),
                                         shape_way(way, ARM_POINTS, fmaxf(on_way - 0.10f, 0))));
    }
    find_bends(arm);
    hang_bag(drape, side, straight, arm);
    find_turns(chest, side, drape->sleeves, arm);
    even_out(arm);
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        keep_off_trunk(joint[JOINT_PELVIS], joint[JOINT_WAIST], &arm->ring[row]);
    }
}

/* Going round her arm the bag comes by her side: there its lower edge is moved out of her, towards
 * the arm. */
static void keep_off_trunk(Vec3 pelvis, Vec3 waist, Ring *ring) {
    const Vec3 up = vec3_sub(waist, pelvis), unit = vec3_norm(up);
    const Vec3 edge = vec3_sub(vec3_add(ring->middle, ring->bag), pelvis);
    const Vec3 arm = vec3_sub(ring->middle, pelvis);
    const Vec3 off = vec3_sub(edge, vec3_scale(unit, vec3_dot(edge, unit)));
    const Vec3 way = vec3_norm(vec3_sub(arm, vec3_scale(unit, vec3_dot(arm, unit))));
    const float inside_m2 = TRUNK_ROUND_M * TRUNK_ROUND_M - vec3_dot(off, off);
    if (inside_m2 > 0) {
        const float on = vec3_dot(off, way), high = vec3_dot(edge, unit) / vec3_len(up);
        const float by_her = shape_smooth(-0.8f, -0.3f, high) * shape_smooth(2.4f, 1.8f, high);
        const float out_m = sqrtf(on * on + inside_m2) - on;
        ring->bag = vec3_add(ring->bag, vec3_scale(way, by_her * out_m));
    }
}

static void find_bends(SleeveArm *arm) {
    for (int32_t row = 1; row < HANG_ROWS - 1; row++) {
        const Ring *before = &arm->ring[row - 1], *after = &arm->ring[row + 1];
        const float way_m = vec3_len(vec3_sub(after->middle, before->middle));
        arm->ring[row].bend =
            vec3_scale(vec3_sub(after->along, before->along), 1 / fmaxf(way_m, 1e-3f));
    }
}

/* The simulated net says how the bag hangs from the arm. */
static void hang_bag(const Drape *drape, int32_t side, float straight, SleeveArm *arm) {
    const Vec3 *joint = drape->pose->joint;
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], elbow = joint[JOINT_ELBOW + side];
    const Vec3 wrist = drape->wrist[side], moved = vec3_sub(wrist, drape->wrist_was[side]);
    const ClothPiece *piece = &drape->cloth->cloth.pieces[OUTFIT_SLEEVE_LEFT + side];
    const int32_t cols = piece->cols;
    Vec3 bag[HEM_POINTS];
    for (int32_t col = 0; col < cols; col++) {
        /* it goes with the arm where that is held off her for the picture */
        const float t = (float)col / (float)(cols - 1), share = (float)(col + 1) / (float)cols;
        const int32_t node = piece->first + col + (piece->rows - 1) * cols;
        const Vec3 hem =
            vec3_add(hero_cloth_at(drape->cloth, node, drape->alpha), vec3_scale(moved, share));
        const Vec3 held = t < arm->elbow
                              ? vec3_lerp(shoulder, elbow, lerpf(SEAM_ON_ARM, 1, t / arm->elbow))
                              : vec3_lerp(elbow, wrist, (t - arm->elbow) / (1 - arm->elbow));
        bag[col] = vec3_sub(hem, held);
        bag[col].z *= bag[col].z > 0 ? BAG_FLIES_UP : 1;
    }
    ease_bag(straight, bag, cols);
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        Ring *ring = &arm->ring[row];
        const Vec3 hangs = shape_way(bag, cols, ring->share);
        const float along_m = vec3_dot(hangs, ring->along);
        const float by_hand = shape_smooth(BAG_ROUND_FROM, 1, ring->share);
        const float long_ = BAG_LONG * shape_smooth(-0.08f, 0.34f, ring->share) *
                            (1 - (1 - BAG_CORNER) * by_hand * by_hand);
        /* it may trail behind along the arm, but never lie over her hand */
        const float trails_m = clampf(along_m, -trails_most_m(arm, ring->share), 0.01f);
        const Vec3 off = out_of_crook(arm, ring, vec3_sub(hangs, vec3_scale(ring->along, along_m)));
        /* beside an arm that hangs down its weight draws it close */
        const float widest_m =
            lerpf(BAG_WIDEST_M, BAG_HANGING_M, shape_smooth(0.5f, 1, -ring->along.z));
        const float off_m = vec3_len(off);
        const float stays = widest_m * (1 - expf(-off_m / widest_m)) / fmaxf(off_m, 1e-6f);
        ring->bag =
            vec3_scale(vec3_add(vec3_scale(off, stays), vec3_scale(ring->along, trails_m)), long_);
    }
}

/* What hangs from the upper arm along a folded forearm is caught in the fold: left hanging it was a
 * tongue before her elbow. */
static Vec3 out_of_crook(const SleeveArm *arm, const Ring *ring, Vec3 off) {
    const Vec3 fore = arm->ring[HANG_ROWS - 1].along;
    const Vec3 square = vec3_sub(fore, vec3_scale(ring->along, vec3_dot(fore, ring->along)));
    const float square2 = vec3_dot(square, square), into = fmaxf(vec3_dot(off, square), 0);
    const float caught =
        CROOK_CATCHES * arm->bent * shape_smooth(arm->elbow + 0.15f, arm->elbow, ring->share);
    return vec3_sub(off, vec3_scale(square, caught * into / fmaxf(square2, 0.1f)));
}

/* From a folded forearm it does not trail back beyond the elbow: there it stood up in a corner. */
static float trails_most_m(const SleeveArm *arm, float share) {
    const float from_elbow_m = fmaxf(share - arm->elbow, 0) * arm->long_m;
    const float by_elbow_m = 0.02f + 0.5f * from_elbow_m;
    return lerpf(BAG_TRAILS_M, fminf(by_elbow_m, BAG_TRAILS_M), arm->bent);
}

/* Its few nodes hang each for itself, which would draw the lower edge out into a point: neighbours
 * share, and more so when the arm is folded and the elbow alone carries. `straight`: 1 a stretched
 * arm, -1 one folded flat. */
static void ease_bag(float straight, Vec3 *bag, int32_t count) {
    const float share = lerpf(0.5f, 0.75f, shape_smooth(0.35f, -0.4f, straight));
    for (int32_t pass = 0; pass < BAG_PASSES; pass++) {
        Vec3 before = bag[0];
        for (int32_t i = 0; i < count; i++) {
            const Vec3 was = bag[i], after = bag[i < count - 1 ? i + 1 : i];
            bag[i] = vec3_lerp(was, vec3_lerp(before, after, 0.5f), share);
            before = was;
        }
    }
}

/* How far each ring is turned round the arm. The bag draws it to its own side, all of the sleeve
 * together, for where the arm points along the hanging cloth the bag is short and spins round. It
 * goes there no faster than cloth does (`memory`) and not far against the next ring. Turns are
 * counted on, past half a turn too, from where the lower end of the armhole goes with the arm: an
 * angle that starts anew at half a turn would throw the cloth to the other side of the arm. */
static void find_turns(const BodyAxes *chest, int32_t side, SleeveMemory *memory, SleeveArm *arm) {
    const Vec3 falls = vec3_norm(vec3_add(chest->up, vec3_scale(chest->fwd, 0.5f)));
    Vec3 under[HANG_ROWS], aside[HANG_ROWS], way = under_arm(chest, side, arm->ring[0].along);
    Vec2 mean = { 0, 0 };
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const Vec3 along = arm->ring[row].along, bag = arm->ring[row].bag;
        way = vec3_norm(vec3_sub(way, vec3_scale(along, vec3_dot(way, along))));
        under[row] = way;
        aside[row] = vec3_cross(along, way);
        mean.x += vec3_dot(bag, under[row]) / HANG_ROWS;
        mean.y += vec3_dot(bag, aside[row]) / HANG_ROWS;
    }
    mean.x -= BAG_FIRM_M * vec3_dot(falls, under[0]);
    mean.y -= BAG_FIRM_M * vec3_dot(falls, aside[0]);
    float rest[HANG_ROWS], turns[HANG_ROWS];
    find_rest(under, aside, arm->since_s, memory ? memory->rest[side] : NULL, rest);
    float turn = rest[HANG_ROWS - 1];
    for (int32_t row = HANG_ROWS - 1; row >= 0; row--) { /* the bag is longest by her hand */
        Ring *ring = &arm->ring[row];
        const float to = atan2f(mean.y + vec3_dot(ring->bag, aside[row]),
                                mean.x + vec3_dot(ring->bag, under[row]));
        float own = turn + half_turns(to - turn);
        if (arm->since_s >= 0) {
            const Vec3 was =
                turned_with(memory->along[side][row], ring->along, memory->down[side][row]);
            const float is = atan2f(vec3_dot(was, aside[row]), vec3_dot(was, under[row]));
            const float before = memory->turn[side][row];
            const float round_m = BY_SEAM_M + vec3_len(memory->bag[side][row]);
            own = follows(before + half_turns(is - before), to, rest[row],
                          TURNS_MPS / round_m * arm->since_s);
        }
        turn =
            row == HANG_ROWS - 1 ? own : clampf(own, turn - RING_TURNS_RAD, turn + RING_TURNS_RAD);
        const float free = fminf(2 * ring->share, 1);
        const float most = lerpf(SEAM_TURNS_RAD, WOUND_RAD, free);
        turn = clampf(turn, free * rest[row] - most, free * rest[row] + most);
        ring->down =
            vec3_add(vec3_scale(under[row], cosf(turn)), vec3_scale(aside[row], sinf(turn)));
        turns[row] = turn;
    }
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        Ring *ring = &arm->ring[row];
        ring->bag = vec3_scale(ring->bag, 1 - TWIST_GATHERS * twisted(turns, row));
        lead_bag(ring, memory ? &memory->bag[side][row] : NULL, BLOWN_MPS * arm->since_s);
        if (memory) {
            memory->turn[side][row] = turns[row];
            memory->along[side][row] = ring->along;
            memory->down[side][row] = ring->down;
        }
    }
}

/* While the cloth changes sides some rings are gathered and their neighbours full: that cut a notch
 * into the sleeve. Each hangs as those round it do, against its own ring. */
static void even_out(SleeveArm *arm) {
    Vec3 bag[HANG_ROWS];
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const Ring *ring = &arm->ring[row];
        bag[row] = (Vec3){ vec3_dot(ring->bag, ring->down),
                           vec3_dot(ring->bag, vec3_cross(ring->along, ring->down)),
                           vec3_dot(ring->bag, ring->along) };
    }
    for (int32_t row = 1; row < HANG_ROWS - 1; row++) {
        const int32_t to_end = row < HANG_ROWS - 1 - row ? row : HANG_ROWS - 1 - row;
        const int32_t reach = to_end < EVEN_ROWS ? to_end : EVEN_ROWS;
        Vec3 sum = { 0, 0, 0 };
        float weights = 0;
        for (int32_t i = -reach; i <= reach; i++) {
            const float weight = (float)(reach + 1 - abs(i));
            sum = vec3_add(sum, vec3_scale(bag[row + i], weight));
            weights += weight;
        }
        Ring *ring = &arm->ring[row];
        sum = vec3_scale(sum, 1 / weights);
        ring->bag = vec3_add(vec3_scale(ring->along, sum.z),
                             vec3_add(vec3_scale(ring->down, sum.x),
                                      vec3_scale(vec3_cross(ring->along, ring->down), sum.y)));
    }
}

/* 0..1: cloth that hangs to one side here and to the other a little farther on is drawn together */
static float twisted(const float *turns, int32_t row) {
    const int32_t before = row > TWIST_ROWS ? row - TWIST_ROWS : 0;
    const int32_t after = row < HANG_ROWS - TWIST_ROWS ? row + TWIST_ROWS : HANG_ROWS - 1;
    const float by_row = fabsf(turns[after] - turns[before]) / (float)(after - before);
    return shape_smooth(0.3f * RING_TURNS_RAD, RING_TURNS_RAD, by_row);
}

/* since the picture before; below 0: there is none to go on from */
static float recalls_s(SleeveMemory *memory, int32_t side) {
    if (!memory) {
        return -1;
    }
    const double since_s = memory->now_s - memory->then_s[side];
    memory->then_s[side] = memory->now_s;
    return since_s >= 0 && since_s < FORGETS_S ? (float)since_s : -1;
}

/* The turn of each ring with which its cloth would hang straight down. An arm that hangs itself has
 * none: there it is that of the armhole. */
static void find_rest(const Vec3 *under, const Vec3 *aside, float since_s, float *was,
                      float *rest) {
    float before = 0;
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const float to = atan2f(-aside[row].z, ARMHOLE_HOLDS - under[row].z);
        before += half_turns(to - before);
        const float most_rad = RESTS_RADPS * since_s;
        rest[row] =
            since_s < 0 ? before : was[row] + clampf(before - was[row], -most_rad, most_rad);
        if (was) {
            was[row] = rest[row];
        }
    }
}

/* The shorter way round, but never over the top of the arm: cloth comes home below it. */
static float follows(float turn, float to, float rest, float most_rad) {
    float goal = turn + half_turns(to - turn);
    goal -= fabsf(goal - rest) > OVER_TOP_RAD ? copysignf(TAU_F, goal - rest) : 0;
    return turn + clampf(goal - turn, -most_rad, most_rad);
}

/* The bag goes round the arm with its ring, never through it: it hangs the way it is blown as far
 * as the ring looks there, and by the ring when that looks the other way. What it does against its
 * ring takes time too: `was`, and at most `most_m` from there (below 0: at once). */
static void lead_bag(Ring *ring, Vec3 *was, float most_m) {
    const Vec3 square = vec3_cross(ring->along, ring->down);
    const float x = vec3_dot(ring->bag, ring->down), y = vec3_dot(ring->bag, square);
    const float whole_m = hypotf(x, y), off = y / fmaxf(whole_m, 1e-6f); /* 0 behind it too */
    /* falling past the arm from one side to the other it is gathered close to it */
    const float long_m = whole_m * shape_smooth(-1, 0.2f, x / fmaxf(whole_m, 1e-6f));
    Vec3 bag = { long_m * cosf(off), long_m * sinf(off), vec3_dot(ring->bag, ring->along) };
    /* what flies up against the rest of the sleeve would draw its lower edge through her arm */
    bag.x = fmaxf(bag.x, BAG_OFF_ARM * fmaxf(-bag.z, 0));
    if (was && most_m >= 0) {
        const Vec3 way = vec3_sub(bag, *was);
        bag = vec3_add(*was, vec3_scale(way, fminf(most_m / fmaxf(vec3_len(way), 1e-6f), 1)));
    }
    if (was) {
        *was = bag;
    }
    ring->bag = vec3_add(vec3_scale(ring->along, bag.z),
                         vec3_add(vec3_scale(ring->down, bag.x), vec3_scale(square, bag.y)));
}

/* Where the lower end of the armhole goes when the arm turns in it: known for an arm held out half
 * and half forward, and from there it turns no more than it has to. So it jumps nowhere but for an
 * arm that points back through her neck. */
static Vec3 under_arm(const BodyAxes *chest, int32_t side, Vec3 along) {
    const Vec3 out = vec3_scale(chest->left, side_sign(side));
    const Vec3 held =
        vec3_norm(vec3_add(vec3_add(vec3_scale(chest->fwd, 0.5f), vec3_scale(out, 0.6f)),
                           vec3_scale(chest->up, -0.6f)));
    const Vec3 low = vec3_sub(vec3_scale(vec3_cross(held, chest->fwd), side_sign(side)),
                              vec3_scale(chest->up, 0.3f));
    const Vec3 under = vec3_norm(vec3_sub(low, vec3_scale(held, vec3_dot(low, held))));
    return turned_with(held, along, under);
}

/* what is fast to something that pointed along `was` and now along `is`, both unit: it turns no
 * more than it has to */
static Vec3 turned_with(Vec3 was, Vec3 is, Vec3 v) {
    const Vec3 axis = vec3_cross(was, is), once = vec3_cross(axis, v);
    const float share = 1 / fmaxf(1 + vec3_dot(was, is), 0.02f);
    return vec3_add(v, vec3_add(once, vec3_scale(vec3_cross(axis, once), share)));
}

/* where on a way a share of its length is: its points do not lie at equal distances */
static float evenly(const Vec3 *way, int32_t count, float share) {
    float long_m[ARM_POINTS] = { 0 };
    for (int32_t i = 1; i < count; i++) {
        long_m[i] = long_m[i - 1] + vec3_len(vec3_sub(way[i], way[i - 1]));
    }
    const float at_m = share * long_m[count - 1];
    int32_t i = 1;
    while (i < count - 1 && long_m[i] < at_m) {
        i++;
    }
    const float step_m = fmaxf(long_m[i] - long_m[i - 1], 1e-6f);
    return ((float)(i - 1) + (at_m - long_m[i - 1]) / step_m) / (float)(count - 1);
}

/* Round the arm above, down both sides of the bag and round its lower edge. */
static void ring_points(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points) {
    const Ring *ring = &arm->ring[row];
    const float radius_m =
        lerpf(BY_SEAM_M, BY_HAND_M, shape_smooth(0.1f, 0.8f, ring->share)) - smaller_m;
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
static void fold_ring(const SleeveArm *arm, const Ring *ring, float bag_m, float *aside) {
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
static Creases creases_at(const SleeveArm *arm, const Ring *ring) {
    const float off_elbow = (ring->share - arm->elbow) * arm->long_m;
    const float by_elbow = arm->bent * shape_bell(off_elbow, 0.055f);
    const float on_fore = arm->gathered * shape_smooth(0, 0.05f, off_elbow);
    const float wave_m = 0.0065f * fmaxf(by_elbow, on_fore), wave = TAU_F * off_elbow / 0.052f;
    const float slant = TAU_F * ring->share * arm->long_m / SLANT_WAVE_M;
    const float slant_m = slant_deep_m(ring);
    return (Creases){ wave_m / BY_SEAM_M * sinf(wave), wave_m / BY_SEAM_M * cosf(wave),
                      slant_m / BY_SEAM_M * sinf(slant), slant_m / BY_SEAM_M * cosf(slant) };
}

static float slant_deep_m(const Ring *ring) {
    return lerpf(SLANT_M, SLANT_HELD_M, shape_smooth(0.8f, 0.2f, fabsf(ring->along.z)));
}

/* From the robe over her shoulder to the seam: each column leaves the robe along its cloth and
 * comes to the seam along the arm. */
static void put_over(const FormFrame *chest, int32_t side, const Ring *seam, Vec3 *points) {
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
static void crease_over(const Ring *seam, Vec3 *points) {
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
