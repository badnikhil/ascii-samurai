#include "hero_sleeve.h"

#include <string.h>

#include "hero_dress.h"
#include "hero_shape.h"

#define COLS 40      /* round it, from above the arm down behind it, along the bag and up in front */
#define OVER_ROWS 11 /* over the shoulder, from the robe to the seam */
#define HANG_ROWS 26 /* from the seam to the opening */
#define LINING_ROWS 4
#define OUTER_ROWS (OVER_ROWS + HANG_ROWS - 1) /* the seam is in both */
#define ALL_ROWS (OUTER_ROWS + LINING_ROWS)
#define ARM_POINTS 5
#define HEM_POINTS 8

#define SEAM_ON_ARM 0.46f /* of the upper arm: a kimono's shoulder falls that far */
#define SEAM_FALLS_M 0.012f
#define BY_SEAM_M 0.058f /* its radius round the arm, at the seam and at the hand */
#define BY_HAND_M 0.044f
#define CUFF_ON_ARM 0.97f   /* of the forearm: where it opens */
#define CUFF_FALLEN 0.70f   /* and out of an arm that is held up, down which it slides */
#define BAG_THICK_M 0.013f  /* half of it, at its lower edge */
#define BAG_LONG 0.94f      /* of the net of the cloth */
#define BAG_CORNER 0.80f    /* the lower corner at the hand is round: so much is left there */
#define BAG_ROUND_ARM 0.10f /* of its height over the arm: that stays by it, the rest hangs */
/* a cut flings the net of the cloth up over her arm; drawn so it stands there like a board */
#define BAG_FLIES_UP 0.3f
#define BAG_FIRM_M 0.10f /* a bag shorter than that does not say where down is */
/* the seam in the cloth: from the middle of her front to above the arm, and down from her shoulder */
#define SEAM_ASIDE_M 0.37f
#define SEAM_DOWN_M 0.20f
#define ELBOW_BOW 0.22f
#define BAG_PASSES 2
#define CROOK_FREE 0.45f
#define CROOK_MOST 0.85f
#define BAG_OFF_ARM 0.55f /* of how far it trails along the arm: so far from it at least */
#define LINING_IN_M 0.006f
#define LINING_DEEP_M 0.030f /* from row to row */

typedef struct { /* one ring of the sleeve where it is on the arm */
    Vec3 middle, along, down; /* down: unit, square to the arm, where it hangs */
    Vec3 bag;                 /* from the middle to the lower edge */
    Vec3 bend;                /* 1/m: towards the middle of the bow that the arm makes here */
    float share;              /* 0 at the seam .. 1 at the opening */
    float sleeve_m;           /* how far down the sleeve, as it was sewn */
} Ring;

typedef struct {
    Ring ring[HANG_ROWS];
    float long_m;     /* of the sleeve, as sewn */
    float elbow;      /* its share */
    float bent;       /* 0 a straight arm .. 1 a folded one */
    float gathered;   /* 0..1: how far it has slid down an arm held up */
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
    const Vec3 seam = { 0, out * (HALF_SHOULDERS_M + 0.02f),
                        STAND_SHOULDER_M - SEAM_ON_ARM * UPPER_ARM_M };
    for (int32_t row = 0; row < HANG_ROWS; row++) {
        const float share = (float)row / (HANG_ROWS - 1);
        const Vec3 inwards = { 0, -out, 0 };
        arm.ring[row] = (Ring){ vec3_add(seam, (Vec3){ 0, 0, -share * arm.long_m }),
                                { 0, 0, -1 },
                                inwards,
                                vec3_scale(inwards, 0.24f * shape_smooth(-0.05f, 0.4f, share)),
                                { 0, 0, 0 },
                                share,
                                share * arm.long_m };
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
        places[i] = (Vec2){ (float)(i % (COLS + 1)) / COLS,
                            (float)(i / (COLS + 1)) / (OUTER_ROWS - 1) };
    }
    form_set_places(places);
}

/* The threads go on out of the robe: over the shoulder they turn into the arm, then they run down
 * it. Behind and in front the cloth is counted alike. */
static void set_weave(const SleeveArm *arm, const Vec3 *points, int32_t side) {
    const float out = side_sign(side);
    Vec3 weave[ALL_ROWS * (COLS + 1)];
    for (int32_t row = 0; row < ALL_ROWS; row++) {
        float round_m = 0; /* from above the arm */
        const Vec3 *ring = points + (row < OVER_ROWS ? OVER_ROWS - 1 : row) * COLS;
        for (int32_t half = 0; half <= COLS / 2; half++) {
            round_m += half > 0 ? vec3_len(vec3_sub(ring[half], ring[half - 1])) : 0;
            const float down_m = row < OUTER_ROWS && row >= OVER_ROWS
                                     ? arm->ring[row - OVER_ROWS + 1].sleeve_m
                                 : row >= OUTER_ROWS
                                     ? arm->long_m + LINING_DEEP_M * (float)(row - OUTER_ROWS + 1)
                                     : 0;
            Vec2 at = { SEAM_ASIDE_M - round_m, SEAM_DOWN_M + down_m };
            for (int32_t mirror = 0; mirror < 2; mirror++) {
                const int32_t col = mirror ? COLS - half : half;
                Vec2 here = at;
                if (row < OVER_ROWS) {
                    const Vec2 from = armhole[side][col % COLS].cloth_m;
                    const Vec2 first = { out * from.x, from.y };
                    const float t = (float)row / (OVER_ROWS - 1), way_m =
                        0.4f * hypotf(at.x - first.x, at.y - first.y);
                    const Vec2 leaves = { first.x + way_m, first.y };
                    const Vec2 comes = { at.x, at.y - way_m };
                    const float u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t,
                                d = t * t * t;
                    here = (Vec2){ a * first.x + b * leaves.x + c * comes.x + d * at.x,
                                   a * first.y + b * leaves.y + c * comes.y + d * at.y };
                }
                here.x *= out;
                weave[col + row * (COLS + 1)] = hero_dress_weave(here);
            }
        }
    }
    form_set_weave(weave);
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

float hero_sleeve_slid(Vec3 elbow, Vec3 wrist) {
    return shape_smooth(0.35f, 0.90f, vec3_norm(vec3_sub(wrist, elbow)).z);
}

static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm) {
    const Vec3 *joint = drape->pose->joint;
    const BodyAxes *chest = &drape->pose->axes[TURNS_WITH_CHEST];
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], elbow = joint[JOINT_ELBOW + side];
    const Vec3 wrist = drape->wrist[side];
    const Vec3 upper = vec3_norm(vec3_sub(elbow, shoulder)), fore = vec3_norm(vec3_sub(wrist, elbow));
    const float straight = vec3_dot(upper, fore);
    arm->gathered = hero_sleeve_slid(elbow, wrist);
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
        ring->sleeve_m = ring->share * arm->long_m;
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
        const float long_ = BAG_LONG * shape_smooth(-0.08f, 0.34f, ring->share) *
                            lerpf(1, BAG_CORNER, shape_smooth(0.82f, 1, ring->share));
        /* it may trail behind along the arm, but never lie over her hand */
        const float trails_m = clampf(along_m, -0.20f, 0.01f);
        ring->bag = vec3_scale(vec3_add(hangs, vec3_scale(ring->along, trails_m - along_m)), long_);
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
    const float bag_m = vec3_len(ring->bag), long_m = fmaxf(bag_m - smaller_m, 0);
    /* flat only where the bag hangs the way the ring looks */
    const float flat = shape_smooth(0.05f, 0.18f, vec3_dot(ring->bag, ring->down) - smaller_m);
    for (int32_t col = 0; col < COLS; col++) {
        const float turn = TAU_F * (float)col / COLS, hang = hangs_at(col);
        const float thick_m = lerpf(radius_m, fminf(radius_m, BAG_THICK_M),
                                    flat * shape_smooth(0.3f, 1, below(col)));
        const float round_m = 1 + crease_m(arm, ring, turn) / BY_SEAM_M;
        const Vec3 round = vec3_add(
            vec3_scale(side, round_m * thick_m * sinf(turn) + fold_m(arm, ring, hang, bag_m)),
            vec3_scale(ring->down, -round_m * radius_m * cosf(turn)));
        const Vec3 hung = vec3_scale(ring->bag, hang * long_m / fmaxf(bag_m, 1e-6f));
        points[col] = vec3_add(ring->middle, before_bow(ring, vec3_add(round, hung)));
    }
}

/* The bag hangs in long folds, straight down: across them the cloth swings to one side and the
 * other, not at all by the arm and most at its lower edge. */
static float fold_m(const SleeveArm *arm, const Ring *ring, float hangs, float bag_m) {
    const float falls_along = vec3_dot(ring->bag, ring->along) / fmaxf(bag_m, 0.05f);
    const float across_m = (ring->share - arm->elbow) * arm->long_m *
                               sqrtf(fmaxf(1 - falls_along * falls_along, 0)) -
                           hangs * bag_m * falls_along;
    const float deep_m = 0.058f * bag_m * hangs * hangs;
    return deep_m * (sinf(TAU_F * across_m / 0.110f + 0.7f) +
                     0.3f * sinf(TAU_F * across_m / 0.067f + 2.1f));
}

/* Round the arm the cloth is creased where the elbow bends it, and pushed together where it has
 * slid down; from the shoulder folds run slantwise round it. */
static float crease_m(const SleeveArm *arm, const Ring *ring, float turn) {
    const float off_elbow = (ring->share - arm->elbow) * arm->long_m;
    const float by_elbow = arm->bent * shape_bell(off_elbow, 0.055f);
    const float on_fore = arm->gathered * shape_smooth(0, 0.05f, off_elbow);
    const float waves = sinf(TAU_F * off_elbow / 0.040f + 1.3f * sinf(turn + 0.6f));
    const float slant = sinf(2 * turn + TAU_F * ring->sleeve_m / 0.13f + 0.5f);
    return 0.0055f * fmaxf(by_elbow, 0.8f * on_fore) * waves + 0.0030f * slant;
}

/* From the robe over her shoulder to the seam: each column leaves the robe along its cloth and
 * comes to the seam along the arm. */
static void put_over(const FormFrame *chest, int32_t side, const Ring *seam, Vec3 *points) {
    const Vec3 *last = points + (OVER_ROWS - 1) * COLS;
    for (int32_t col = 0; col < COLS; col++) {
        const ArmholePoint from = armhole[side][col];
        const Vec3 at = form_frame_point(chest, from.at);
        const float way_m = 0.40f * vec3_len(vec3_sub(last[col], at));
        const Vec3 leaves = vec3_add(at, vec3_scale(body_axes_vector(&chest->axes, from.in), way_m));
        const Vec3 comes = vec3_sub(last[col], vec3_scale(seam->along, way_m));
        for (int32_t row = 0; row < OVER_ROWS - 1; row++) {
            const float t = (float)row / (OVER_ROWS - 1);
            points[col + row * COLS] =
                vec3_lerp(vec3_lerp(vec3_lerp(at, leaves, t), vec3_lerp(leaves, comes, t), t),
                          vec3_lerp(vec3_lerp(leaves, comes, t), vec3_lerp(comes, last[col], t), t),
                          t);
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
        const float way_m =
            hero_katana_clear_m(drape->katana, points[i], out, DRAPE_OFF_SWORD_M);
        points[i] = vec3_add(points[i], vec3_scale(out, 0.9f * hangs_at(i % COLS) *
                                                            fminf(way_m, DRAPE_OFF_SWORD_MOST_M)));
    }
}
