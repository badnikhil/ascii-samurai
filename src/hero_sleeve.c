#include "hero_sleeve.h"

#include <string.h>

#include "hero_dress.h"
#include "hero_shape.h"

#define COLS 40 /* round it, from above the arm down behind it, along the bag and up in front */
#define OVER_ROWS 11 /* over the shoulder, from the robe to the seam */
#define HANG_ROWS 34 /* from the seam to the opening */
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
#define FLAT_ROUNDS 400
#define FLAT_GIVES 0.4f
#define FLAT_STIFF 0.2f
#define IRONINGS 3
#define CUT_ASIDE 0.20f /* her arm is held out so far when the cloth is laid out */
#define ELBOW_BOW 0.22f
#define BAG_PASSES 2
#define CROOK_FREE 0.45f
#define CROOK_MOST 0.85f
#define BAG_OFF_ARM 0.55f /* of how far it trails along the arm: so far from it at least */
/* A kimono sleeve is open only by the hand; below that its two sides are sewn together. */
#define OPEN_TO 0.10f /* of the bag's height */
#define SEWN_FROM 0.70f
#define SEWN_THICK_M 0.0035f
#define LINING_IN_M 0.006f
#define LINING_DEEP_M 0.030f /* from row to row */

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
} SleeveArm;

static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm);
static void find_bends(SleeveArm *arm);
static void hang_bag(const Drape *drape, int32_t side, float straight, SleeveArm *arm);
static void ease_bag(float straight, Vec3 *bag, int32_t count);
static void find_down(Vec3 first, SleeveArm *arm);
static float evenly(const Vec3 *way, int32_t count, float share);
static void ring_points(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points);
static float fold_m(const SleeveArm *arm, const Ring *ring, float hangs, float bag_m);
static float crease_m(const SleeveArm *arm, const Ring *ring, float turn);
static Vec3 before_bow(const Ring *ring, Vec3 off);
static void put_over(const FormFrame *chest, int32_t side, const Ring *seam, Vec3 *points);
static void put_lining(const SleeveArm *arm, Vec3 *points);
static void lay_over_sword(const Drape *drape, Vec3 *points);
static void set_places(void);
static void set_weave(const SleeveArm *arm, const Vec3 *points, int32_t side);
static void smooth_flat(float share, Vec2 *flat);
static int32_t half_col(int32_t half, int32_t nth);
static void guess_flat(const SleeveArm *arm, int32_t half, int32_t side, const float *across_m,
                       Vec2 *flat);
static void pull_even(Vec2 *a, Vec2 *b, float long_m, bool holds_a, bool holds_b);

/* where the columns leave the robe; it never changes */
static ArmholePoint armhole[SIDE_COUNT][COLS];

/* 0 over the arm .. 1 at the lower edge of the bag */
static float below(int32_t col) {
    return 0.5f - 0.5f * cosf(TAU_F * (float)col / COLS);
}

static float hangs_at(int32_t col) {
    return shape_smooth(BAG_ROUND_ARM, 1, below(col));
}

/* As it lies when her arm hangs down and the bag is spread out beside it. */
void hero_sleeve_cut(int32_t side) {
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

/* The threads go on out of the robe over the shoulder into the sleeve: front and back are each laid
 * out flat, the edge at the robe where it lies in the robe's cloth. Under the arm, where no cloth
 * could lie flat, it is not held: there a kimono is open. */
static void set_weave(const SleeveArm *arm, const Vec3 *points, int32_t side) {
    Vec3 weave[ALL_ROWS * (COLS + 1)];
    for (int32_t half = 0; half < 2; half++) {
        Vec2 flat[ALL_ROWS * HALF_COLS];
        float across_m[ALL_ROWS * HALF_COLS], down_m[ALL_ROWS * HALF_COLS];
        float slant_m[ALL_ROWS * HALF_COLS];
        for (int32_t i = 0; i < ALL_ROWS * HALF_COLS; i++) {
            const int32_t row = i / HALF_COLS, nth = i % HALF_COLS;
            const Vec3 here = points[half_col(half, nth) + row * COLS];
            const Vec3 next = points[half_col(half, nth + 1) + row * COLS];
            const Vec3 under = points[half_col(half, nth) + (row + 1) % ALL_ROWS * COLS];
            const float signs = lerpf(SIGNS_SHOULDER, SIGNS_SLEEVE,
                                      shape_smooth(0.2f, 1.4f, (float)row / (OVER_ROWS - 1)));
            across_m[i] = signs * vec3_len(vec3_sub(next, here));
            down_m[i] = signs * vec3_len(vec3_sub(under, here));
            slant_m[i] = signs * vec3_len(vec3_sub(under, next));
        }
        guess_flat(arm, half, side, across_m, flat);
        for (int32_t round = 0; round < FLAT_ROUNDS; round++) {
            for (int32_t i = 0; i < ALL_ROWS * HALF_COLS; i++) {
                const bool is_last = i % HALF_COLS == HALF_COLS - 1, is_edge = i < SEWN_COLS;
                if (!is_last) {
                    pull_even(&flat[i], &flat[i + 1], across_m[i], is_edge, i + 1 < SEWN_COLS);
                }
                if (i < (ALL_ROWS - 1) * HALF_COLS) {
                    pull_even(&flat[i], &flat[i + HALF_COLS], down_m[i], is_edge, false);
                    if (!is_last) {
                        pull_even(&flat[i + 1], &flat[i + HALF_COLS], slant_m[i], i + 1 < SEWN_COLS,
                                  false);
                    }
                }
            }
            smooth_flat(FLAT_STIFF * (1 - (float)round / FLAT_ROUNDS), flat);
        }
        for (int32_t i = 0; i < IRONINGS; i++) {
            smooth_flat(1, flat);
        }
        for (int32_t i = 0; i < ALL_ROWS * HALF_COLS; i++) {
            const int32_t nth = i % HALF_COLS, col = half ? COLS - nth : nth;
            weave[col + i / HALF_COLS * (COLS + 1)] =
                hero_dress_weave((Vec2){ side_sign(side) * flat[i].x, flat[i].y });
        }
    }
    form_set_weave(weave);
}

/* Pulled at its threads alone it would crumple, so it is stiff at first and gives way. */
static void smooth_flat(float share, Vec2 *flat) {
    for (int32_t i = SEWN_COLS; i < ALL_ROWS * HALF_COLS; i++) {
        const int32_t row = i / HALF_COLS, nth = i % HALF_COLS;
        Vec2 to = flat[i];
        if (nth > 0 && nth < HALF_COLS - 1) {
            to = vec2_scale(vec2_add(flat[i - 1], flat[i + 1]), 0.5f);
        }
        if (row > 0 && row < ALL_ROWS - 1) {
            const Vec2 along = vec2_scale(vec2_add(flat[i - HALF_COLS], flat[i + HALF_COLS]), 0.5f);
            to = vec2_scale(vec2_add(to, along), 0.5f);
        }
        flat[i] = vec2_add(flat[i], vec2_scale(vec2_sub(to, flat[i]), share));
    }
}

/* from above the arm to under it, on the one side of it or the other */
static int32_t half_col(int32_t half, int32_t nth) {
    return half ? (COLS - nth) % COLS : nth;
}

/* roughly, to begin with: straight from the robe to the seam, then down */
static void guess_flat(const SleeveArm *arm, int32_t half, int32_t side, const float *across_m,
                       Vec2 *flat) {
    for (int32_t row = 0; row < ALL_ROWS; row++) {
        const float over = fminf((float)row / (OVER_ROWS - 1), 1);
        const float down_m = arm->long_m * fmaxf((float)(row - OVER_ROWS + 1) / (HANG_ROWS - 1), 0);
        const int32_t ring = row < OVER_ROWS    ? OVER_ROWS - 1
                             : row < OUTER_ROWS ? row
                                                : OUTER_ROWS - 1;
        float aside_m = SEAM_ASIDE_M;
        for (int32_t nth = 0; nth < HALF_COLS; nth++) {
            const Vec2 robe = armhole[side][half_col(half, nth)].cloth_m;
            flat[nth + row * HALF_COLS] = (Vec2){ lerpf(side_sign(side) * robe.x, aside_m, over),
                                                  lerpf(robe.y, SEAM_DOWN_M, over) + down_m };
            aside_m -= across_m[nth + ring * HALF_COLS];
        }
    }
}

/* two places in flat cloth come nearer to lying `long_m` apart; one that is held stays */
static void pull_even(Vec2 *a, Vec2 *b, float long_m, bool holds_a, bool holds_b) {
    if (holds_a && holds_b) {
        return;
    }
    const Vec2 way = vec2_sub(*b, *a);
    const float now_m = fmaxf(vec2_len(way), 1e-5f);
    const float share = (holds_a || holds_b ? 1.0f : 0.5f) * FLAT_GIVES * (now_m - long_m) / now_m;
    if (!holds_a) {
        *a = vec2_add(*a, vec2_scale(way, share));
    }
    if (!holds_b) {
        *b = vec2_sub(*b, vec2_scale(way, share));
    }
}

void hero_sleeve_put(FormFitting *fit, const Drape *drape, int32_t side) {
    const FormFrame chest = { drape->pose->joint[JOINT_WAIST],
                              drape->pose->axes[TURNS_WITH_CHEST],
                              { 0, 0, STAND_WAIST_M } };
    SleeveArm arm = { .long_m = 0 };
    lay_arm(drape, side, &arm);
    Vec3 points[ALL_ROWS * COLS];
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        ring_points(&arm, row, 0, points + (OVER_ROWS - 1 + row) * COLS);
    }
    put_over(&chest, side, &arm.ring[0], points);
    put_lining(&arm, points);
    if (side == SIDE_LEFT) {
        lay_over_sword(drape, points);
    }
    form_put_points(fit, points);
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
    find_down(vec3_scale(vec3_add(chest->up, vec3_scale(chest->fwd, 0.5f)), -1), arm);
}

static void find_bends(SleeveArm *arm) {
    for (int32_t row = 1; row < HANG_ROWS - 1; row++) {
        const Ring *before = &arm->ring[row - 1], *after = &arm->ring[row + 1];
        const float way_m = vec3_len(vec3_sub(after->middle, before->middle));
        arm->ring[row].bend =
            vec3_scale(vec3_sub(after->along, before->along), 1 / fmaxf(way_m, 1e-3f));
    }
}

/* In the crook of the elbow the rings lean towards each other: past the middle of the bow they
 * would change places and turn the cloth inside out. So nothing goes farther than close to it. */
static Vec3 before_bow(const Ring *ring, Vec3 off) {
    const float share = vec3_dot(off, ring->bend);
    if (share < CROOK_FREE) {
        return off;
    }
    const float room = CROOK_MOST - CROOK_FREE;
    const float goes = CROOK_FREE + room * (1 - expf(-(share - CROOK_FREE) / room));
    const float bend2 = vec3_dot(ring->bend, ring->bend);
    return vec3_add(off, vec3_scale(ring->bend, (goes - share) / bend2));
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
        const float trails_m = clampf(along_m, -0.20f, 0.01f);
        const Vec3 off = vec3_sub(hangs, vec3_scale(ring->along, along_m));
        /* beside an arm that hangs down its weight draws it close */
        const float widest_m =
            lerpf(BAG_WIDEST_M, BAG_HANGING_M, shape_smooth(0.5f, 1, -ring->along.z));
        const float off_m = vec3_len(off);
        const float stays = widest_m * (1 - expf(-off_m / widest_m)) / fmaxf(off_m, 1e-6f);
        ring->bag =
            vec3_scale(vec3_add(vec3_scale(off, stays), vec3_scale(ring->along, trails_m)), long_);
    }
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

/* Where the arm points along the cloth that hangs from it, the bag is short and its own way spins
 * round. So a direction is carried down the arm from her shoulder, and the bag turns it as far as
 * it is long; all of the sleeve together, or it would be wrung. */
static void find_down(Vec3 first, SleeveArm *arm) {
    Vec3 carried[HANG_ROWS], square[HANG_ROWS], way = first;
    Vec2 mean = { BAG_FIRM_M, 0 };
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const Vec3 along = arm->ring[row].along, bag = arm->ring[row].bag;
        way = vec3_norm(vec3_sub(way, vec3_scale(along, vec3_dot(way, along))));
        carried[row] = way;
        square[row] = vec3_cross(along, way);
        mean.x += vec3_dot(bag, way) / HANG_ROWS;
        mean.y += vec3_dot(bag, square[row]) / HANG_ROWS;
    }
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        Ring *ring = &arm->ring[row];
        const float x = mean.x + vec3_dot(ring->bag, carried[row]);
        const float y = mean.y + vec3_dot(ring->bag, square[row]);
        ring->down = vec3_norm(vec3_add(vec3_scale(carried[row], x), vec3_scale(square[row], y)));
        /* what flies up against the rest of the sleeve would draw its lower edge through her arm */
        const float off_m = vec3_dot(ring->bag, ring->down);
        const float least_m = BAG_OFF_ARM * fmaxf(-vec3_dot(ring->bag, ring->along), 0);
        ring->bag = vec3_add(ring->bag, vec3_scale(ring->down, fmaxf(least_m - off_m, 0)));
    }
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
    const float bag_m = vec3_len(ring->bag);
    /* flat only where the bag hangs the way the ring looks */
    const float flat = shape_smooth(0.05f, 0.18f, vec3_dot(ring->bag, ring->down) - smaller_m);
    const float sewn_here = flat * shape_smooth(0.90f, 1, ring->share);
    const float along_m = vec3_dot(ring->bag, ring->along);
    const Vec3 trails = vec3_scale(ring->along, along_m);
    for (int32_t col = 0; col < COLS; col++) {
        const float turn = TAU_F * (float)col / COLS;
        const float hang = hangs_at(col);
        const float sewn = sewn_here * shape_smooth(OPEN_TO, SEWN_FROM, hang);
        /* where the sides are sewn together the lining lies between them, fold in fold */
        const float shorter_m = smaller_m * (1 - sewn);
        const float bag_thick_m =
            lerpf(fminf(radius_m, BAG_THICK_M), SEWN_THICK_M - 0.4f * smaller_m, sewn);
        const float thick_m =
            lerpf(radius_m, bag_thick_m, fmaxf(flat * shape_smooth(0.3f, 1, below(col)), sewn));
        const float round_m = 1 + crease_m(arm, ring, turn) / BY_SEAM_M;
        const Vec3 round = vec3_add(
            vec3_scale(side, round_m * thick_m * sinf(turn) + fold_m(arm, ring, hang, bag_m)),
            vec3_scale(ring->down, -round_m * radius_m * cosf(turn)));
        /* by the arm the cloth stays round it, farther off it trails */
        const Vec3 bag = vec3_sub(ring->bag, vec3_scale(trails, 1 - hang));
        const Vec3 hung = vec3_scale(bag, hang * fmaxf(bag_m - shorter_m, 0) / fmaxf(bag_m, 1e-6f));
        points[col] = vec3_add(ring->middle, before_bow(ring, vec3_add(round, hung)));
    }
}

/* The bag hangs in long folds, straight down: across them the cloth swings to one side and the
 * other, not at all by the arm and most at its lower edge. */
static float fold_m(const SleeveArm *arm, const Ring *ring, float hangs, float bag_m) {
    const float down_arm = -ring->along.z; /* 1 an arm that hangs, 0 a level one, -1 one held up */
    const float across_m =
        (ring->share - arm->elbow) * arm->long_m * sqrtf(fmaxf(1 - down_arm * down_arm, 0)) -
        hangs * bag_m * down_arm;
    const float deep_m = 0.055f * bag_m * hangs * lerpf(hangs, 0.75f, shape_smooth(0.6f, 1, hangs));
    return deep_m * (sinf(TAU_F * across_m / 0.120f + 0.7f) +
                     0.25f * sinf(TAU_F * across_m / 0.079f + 2.1f));
}

/* Round the arm the cloth is creased where the elbow bends it, and pushed together where it has
 * slid down; from the shoulder folds run slantwise round it. */
static float crease_m(const SleeveArm *arm, const Ring *ring, float turn) {
    const float off_elbow = (ring->share - arm->elbow) * arm->long_m;
    const float by_elbow = arm->bent * shape_bell(off_elbow, 0.055f);
    const float on_fore = arm->gathered * shape_smooth(0, 0.05f, off_elbow);
    const float waves = sinf(TAU_F * off_elbow / 0.052f + 1.3f * sinf(turn + 0.6f));
    const float slant = sinf(2 * turn + TAU_F * ring->share * arm->long_m / 0.13f + 0.5f);
    return 0.0065f * fmaxf(by_elbow, on_fore) * waves + 0.0030f * slant;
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
static void lay_over_sword(const Drape *drape, Vec3 *points) {
    const Vec3 out = drape->pose->axes[TURNS_WITH_PELVIS].left;
    for (int32_t i = (OVER_ROWS - 1) * COLS; i < ALL_ROWS * COLS; i++) {
        const float way_m = hero_katana_clear_m(drape->katana, points[i], out, DRAPE_OFF_SWORD_M);
        points[i] = vec3_add(points[i], vec3_scale(out, 0.9f * hangs_at(i % COLS) *
                                                            fminf(way_m, DRAPE_OFF_SWORD_MOST_M)));
    }
}
