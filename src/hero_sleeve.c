#include "hero_sleeve.h"

#include <string.h>

#include "flat_cloth.h"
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
#define RING_TURNS_RAD 0.27f /* round the arm, against the next one */
#define SEAM_TURNS_RAD 1.4f  /* against the armhole */
#define BAG_FIRM_M 0.10f     /* a bag shorter than that does not say where down is */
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
} SleeveArm;

/* PERF: what a column always is, worked out once. With it asked for anew at every point the sleeves
 * took a third longer. */
typedef struct {
    float turn_sin, turn_cos; /* round the arm, from above it */
    float hangs;              /* 0 by the arm .. 1 at the lower edge of the bag */
    float flat, sewn;         /* 0..1: how far a side of the bag here, how far below the opening */
    float swings;             /* how far folds swing it, against the lower edge */
    float wave_sin, wave_cos, slant_sin, slant_cos; /* of the phases of its creases */
} Column;
static Column column[COLS];

static void set_columns(void);
static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm);
static void find_bends(SleeveArm *arm);
static void hang_bag(const Drape *drape, int32_t side, float straight, SleeveArm *arm);
static void ease_bag(float straight, Vec3 *bag, int32_t count);
static void find_down(const BodyAxes *chest, int32_t side, SleeveArm *arm);
static Vec3 under_arm(const BodyAxes *chest, int32_t side, Vec3 along);
static void keep_bag_off(Ring *ring);
static float evenly(const Vec3 *way, int32_t count, float share);
static void ring_points(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points);
typedef struct { /* of one ring: how deep, as a share of its radius, times the sine of its phase */
    float wave_sin, wave_cos, slant_sin, slant_cos;
} Creases;
static float fold_m(const SleeveArm *arm, const Ring *ring, const Column *at, float bag_m);
static float wave_at(float turns);
static Creases creases_at(const SleeveArm *arm, const Ring *ring);
static float slant_deep_m(const Ring *ring);
static Vec3 before_bow(const Ring *ring, Vec3 off);
static void put_over(const FormFrame *chest, int32_t side, const Ring *seam, Vec3 *points);
static void crease_over(const Ring *seam, Vec3 *points);
static void put_lining(const SleeveArm *arm, Vec3 *points);
static void lay_over_sword(const Drape *drape, Vec3 *points);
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
        column[col] =
            (Column){ sinf(turn),
                      cosf(turn),
                      hangs,
                      shape_smooth(0.3f, 1, below),
                      shape_smooth(OPEN_TO, SEWN_FROM, hangs),
                      hangs * lerpf(0.25f + 0.75f * hangs, 0.80f, shape_smooth(0.6f, 1, hangs)),
                      sinf(wave),
                      cosf(wave),
                      sinf(slant),
                      cosf(slant) };
    }
}

/* As it lies when her arm hangs down and the bag is spread out beside it. */
void hero_sleeve_cut(int32_t side) {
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
    find_down(chest, side, arm);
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
 * it is long; all of the sleeve together, and no ring far against the next, or it would be wrung.
 */
static void find_down(const BodyAxes *chest, int32_t side, SleeveArm *arm) {
    Vec3 carried[HANG_ROWS], square[HANG_ROWS];
    Vec3 way = vec3_scale(vec3_add(chest->up, vec3_scale(chest->fwd, 0.5f)), -1);
    Vec2 mean = { BAG_FIRM_M, 0 };
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const Vec3 along = arm->ring[row].along, bag = arm->ring[row].bag;
        way = vec3_norm(vec3_sub(way, vec3_scale(along, vec3_dot(way, along))));
        carried[row] = way;
        square[row] = vec3_cross(along, way);
        mean.x += vec3_dot(bag, way) / HANG_ROWS;
        mean.y += vec3_dot(bag, square[row]) / HANG_ROWS;
    }
    const Vec3 under = under_arm(chest, side, arm->ring[0].along);
    float seam = atan2f(vec3_dot(under, square[0]), vec3_dot(under, carried[0])), turn = 0;
    for (int32_t row = HANG_ROWS - 1; row >= 0; row--) { /* the bag is longest by her hand */
        Ring *ring = &arm->ring[row];
        const float own = atan2f(mean.y + vec3_dot(ring->bag, square[row]),
                                 mean.x + vec3_dot(ring->bag, carried[row]));
        const float on = remainderf(own - turn, TAU_F);
        if (row == HANG_ROWS - 1) {
            turn = own;
            seam = own + remainderf(seam - own, TAU_F); /* the short way round */
        } else {
            turn += clampf(on, -RING_TURNS_RAD, RING_TURNS_RAD);
        }
        const float most = lerpf(SEAM_TURNS_RAD, TAU_F, fminf(2 * ring->share, 1));
        turn = clampf(turn, seam - most, seam + most);
        ring->down =
            vec3_add(vec3_scale(carried[row], cosf(turn)), vec3_scale(square[row], sinf(turn)));
        keep_bag_off(ring);
    }
}

/* where the lower end of the armhole goes when the arm turns in it */
static Vec3 under_arm(const BodyAxes *chest, int32_t side, Vec3 along) {
    const Vec3 square = vec3_scale(vec3_cross(along, chest->fwd), side_sign(side));
    return vec3_sub(square, vec3_scale(chest->up, 0.3f));
}

/* what flies up against the rest of the sleeve would draw its lower edge through her arm */
static void keep_bag_off(Ring *ring) {
    const float off_m = vec3_dot(ring->bag, ring->down);
    const float least_m = BAG_OFF_ARM * fmaxf(-vec3_dot(ring->bag, ring->along), 0);
    ring->bag = vec3_add(ring->bag, vec3_scale(ring->down, fmaxf(least_m - off_m, 0)));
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
    const Vec3 trails = vec3_scale(ring->along, vec3_dot(ring->bag, ring->along));
    const Creases creases = creases_at(arm, ring);
    for (int32_t col = 0; col < COLS; col++) {
        const Column *c = &column[col];
        const float sewn = sewn_here * c->sewn;
        /* where the sides are sewn together the lining lies between them, fold in fold */
        const float shorter_m = smaller_m * (1 - sewn);
        const float bag_thick_m =
            lerpf(fminf(radius_m, BAG_THICK_M), SEWN_THICK_M - 0.4f * smaller_m, sewn);
        const float thick_m = lerpf(radius_m, bag_thick_m, fmaxf(flat * c->flat, sewn));
        const float round = 1 + creases.wave_sin * c->wave_cos + creases.wave_cos * c->wave_sin +
                            creases.slant_sin * c->slant_cos + creases.slant_cos * c->slant_sin;
        const float aside_m = round * thick_m * c->turn_sin + fold_m(arm, ring, c, bag_m);
        const Vec3 off = vec3_add(vec3_scale(side, aside_m),
                                  vec3_scale(ring->down, -round * radius_m * c->turn_cos));
        /* by the arm the cloth stays round it, farther off it trails */
        const Vec3 bag = vec3_sub(ring->bag, vec3_scale(trails, 1 - c->hangs));
        const float share = c->hangs * fmaxf(bag_m - shorter_m, 0) / fmaxf(bag_m, 1e-6f);
        points[col] =
            vec3_add(ring->middle, before_bow(ring, vec3_add(off, vec3_scale(bag, share))));
    }
}

/* PERF: a sine by the turn, to a thousandth; the sleeves ask for 3000 of them. The offset keeps the
 * number whole that is cut off. */
static float wave_at(float turns) {
    const float t = turns - (float)(int32_t)(turns + 1000.5f) + 1000;
    const float bow = 8 * t - 16 * t * fabsf(t);
    return bow + 0.225f * (bow * fabsf(bow) - bow);
}

/* The bag hangs in long folds, straight down: across them the cloth swings to one side and the
 * other, not at all by the arm and most at its lower edge. */
static float fold_m(const SleeveArm *arm, const Ring *ring, const Column *at, float bag_m) {
    const float down_arm = -ring->along.z; /* 1 an arm that hangs, 0 a level one, -1 one held up */
    const float across_m =
        (ring->share - arm->elbow) * arm->long_m * sqrtf(fmaxf(1 - down_arm * down_arm, 0)) -
        at->hangs * bag_m * down_arm;
    return FOLDS * bag_m * at->swings *
           (wave_at(across_m / 0.120f + 0.11f) + 0.25f * wave_at(across_m / 0.079f + 0.33f));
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
            const Column *c = &column[col];
            const Vec3 out = vec3_norm(vec3_sub(ring[col], middle));
            const float out_m = by_sin * c->slant_cos + by_cos * c->slant_sin;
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
static void lay_over_sword(const Drape *drape, Vec3 *points) {
    const Vec3 out = drape->pose->axes[TURNS_WITH_PELVIS].left;
    for (int32_t i = (OVER_ROWS - 1) * COLS; i < ALL_ROWS * COLS; i++) {
        const float hangs = column[i % COLS].hangs;
        if (hangs > 0) {
            const float way_m =
                hero_katana_clear_m(drape->katana, points[i], out, DRAPE_OFF_SWORD_M);
            const float goes_m = 0.9f * hangs * fminf(way_m, DRAPE_OFF_SWORD_MOST_M);
            points[i] = vec3_add(points[i], vec3_scale(out, goes_m));
        }
    }
}
