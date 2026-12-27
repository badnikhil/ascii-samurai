#include "sleeve_arm.h"

#include <math.h>
#include <stdlib.h>

#include "hero_shape.h"

#define ARM_POINTS 5
#define HEM_POINTS 8
#define SEAM_FALLS_M 0.016f
#define CUFF_FALLEN 0.80f /* and out of an arm that is held up, down which it slides */
#define BAG_LONG 0.94f    /* of the net of the cloth */
#define BAG_CORNER 0.50f  /* the lower corner at the hand is round: so much is left there */
#define BAG_ROUND_FROM 0.62f
#define BAG_WIDEST_M 0.60f
#define BAG_HANGING_M 0.24f
#define BAG_LEAST_M 0.15f /* beside an arm that hangs it is a flat bag still, not a pipe */
#define BAG_FALLS_BACK 3.0f /* of that: so far it wants to lie behind such an arm */
#define BAG_FALLS_OUT 0.10f
#define BAG_BY_BENT 0.25f /* so broad beside a bent arm's steep forearm: it lies along it, a fold, */
#define BAG_DROOPS_M 0.06f /* and its lower corner hangs below her wrist */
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
#define ARRIVES_S 0.035f /* near its goal it slows down: stopped at once its edge flicked */
#define HAIR_M 0.0010f   /* what is left is less: it is there, and no picture depends on the last */
#define FORGETS_S 0.1
#define TRUNK_ROUND_M 0.125f
#define BAG_TRAILS_M 0.20f
#define EVEN_ROWS 7  /* to either side */
#define TWIST_ROWS 3 /* to either side */
#define TWIST_GATHERS 0.6f
#define BAG_FIRM_M 0.10f /* a bag shorter than that does not say where down is */
#define ELBOW_BOW 0.05f
#define BAG_PASSES 2
#define CROOK_CATCHES 0.8f
#define BAG_OFF_ARM 0.55f /* of how far it trails along the arm: so far from it at least */

typedef struct { /* square to the arm at each ring: where the armhole's lower end goes, and aside */
    Vec3 under[SLEEVE_RINGS], aside[SLEEVE_RINGS];
    Vec2 drawn; /* where the bag draws all of the sleeve, along them */
} ArmRound;

static void keep_off_trunk(Vec3 pelvis, Vec3 waist, SleeveRing *ring);
static float flat_m(const SleeveRing *ring);
static Vec3 falls_behind(const BodyAxes *chest, int32_t side, const SleeveRing *ring);
static void find_bends(SleeveArm *arm);
static void hang_bag(const Drape *drape, int32_t side, float straight, SleeveArm *arm);
static Vec3 out_of_crook(const SleeveArm *arm, const SleeveRing *ring, Vec3 off);
static float trails_most_m(const SleeveArm *arm, float share);
static void ease_bag(float straight, Vec3 *bag, int32_t count);
static void find_turns(const BodyAxes *chest, int32_t side, SleeveMemory *memory, SleeveArm *arm);
static ArmRound look_round(const BodyAxes *chest, int32_t side, const SleeveArm *arm);
static void turn_bags(const float *turns, int32_t side, SleeveMemory *memory, SleeveArm *arm);
static void even_out(SleeveArm *arm);
static float twisted(const float *turns, int32_t row);
static float recalls_s(SleeveMemory *memory, int32_t side);
static void find_rest(const Vec3 *under, const Vec3 *aside, float since_s, float *was, float *rest);
static float arrives_by(float since_s);
static float follows(float turn, float to, float rest, float most_rad, float arrives);
static void lead_bag(SleeveRing *ring, float least_m, Vec3 *was, float since_s);
static Vec3 under_arm(const BodyAxes *chest, int32_t side, Vec3 along);
static Vec3 turned_with(Vec3 was, Vec3 is, Vec3 v);
static float evenly(const Vec3 *way, int32_t count, float share);

/* PERF: remainderf(turn, TAU_F) in a tenth of its time. Exactly half a turn stays what it is, as
 * there: the cloth as it was cut lies just so. */
static inline float half_turns(float turn) {
    const int32_t whole = (int32_t)(fabsf(turn) / TAU_F + 0.49999f);
    return turn - copysignf(TAU_F * (float)whole, turn);
}

void sleeve_arm_lay(const Drape *drape, int32_t side, SleeveArm *arm) {
    const Vec3 *joint = drape->pose->joint;
    const BodyAxes *chest = &drape->pose->axes[TURNS_WITH_CHEST];
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], elbow = joint[JOINT_ELBOW + side];
    const Vec3 wrist = drape->wrist[side];
    const Vec3 upper = vec3_norm(vec3_sub(elbow, shoulder)),
               fore = vec3_norm(vec3_sub(wrist, elbow));
    const float straight = vec3_dot(upper, fore);
    arm->since_s = recalls_s(drape->sleeves, side);
    arm->gathered = shape_smooth(0.35f, 0.90f, fore.z);
    arm->bent = shape_smooth(0.9f, -0.2f, straight);
    arm->long_m = (1 - SLEEVE_SEAM_ON_ARM) * UPPER_ARM_M + SLEEVE_CUFF_ON_ARM * FOREARM_M;
    arm->elbow = (1 - SLEEVE_SEAM_ON_ARM) * UPPER_ARM_M / arm->long_m;
    const float cuff = lerpf(SLEEVE_CUFF_ON_ARM, CUFF_FALLEN, arm->gathered);
    const Vec3 falls = vec3_scale(chest->up, -SEAM_FALLS_M);
    const Vec3 over = vec3_lerp(shoulder, elbow, 0.5f + 0.5f * SLEEVE_SEAM_ON_ARM);
    const Vec3 under = vec3_lerp(elbow, wrist, 0.5f * cuff);
    /* cloth goes round the elbow in a bow */
    const Vec3 round = vec3_lerp(elbow, vec3_lerp(over, under, 0.5f), ELBOW_BOW);
    const Vec3 way[ARM_POINTS] = { vec3_add(vec3_lerp(shoulder, elbow, SLEEVE_SEAM_ON_ARM), falls),
                                   over, round, under, vec3_lerp(elbow, wrist, cuff) };
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
        SleeveRing *ring = &arm->ring[row];
        ring->share = (float)row / (SLEEVE_RINGS - 1);
        const float on_way = evenly(way, ARM_POINTS, ring->share);
        ring->middle = shape_way(way, ARM_POINTS, on_way);
        ring->along = vec3_norm(vec3_sub(shape_way(way, ARM_POINTS, fminf(on_way + 0.10f, 1)),
                                         shape_way(way, ARM_POINTS, fmaxf(on_way - 0.10f, 0))));
    }
    find_bends(arm);
    hang_bag(drape, side, straight, arm);
    find_turns(chest, side, drape->sleeves, arm);
    even_out(arm);
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
        keep_off_trunk(joint[JOINT_PELVIS], joint[JOINT_WAIST], &arm->ring[row]);
    }
}

/* Going round her arm the bag comes by her side: there its lower edge is moved out of her, towards
 * the arm. */
static void keep_off_trunk(Vec3 pelvis, Vec3 waist, SleeveRing *ring) {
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

/* the least breadth of the bag here */
static float flat_m(const SleeveRing *ring) {
    return BAG_LEAST_M * shape_smooth(0.05f, 0.75f, ring->share) *
           shape_smooth(0.3f, 0.9f, -ring->along.z);
}

/* Which side of a hanging arm the cloth takes the simulation leaves to chance; it is cut so that it
 * falls behind her. */
static Vec3 falls_behind(const BodyAxes *chest, int32_t side, const SleeveRing *ring) {
    const Vec3 way = vec3_add(vec3_scale(chest->fwd, -1),
                              vec3_scale(chest->left, BAG_FALLS_OUT * side_sign(side)));
    const Vec3 square = vec3_sub(way, vec3_scale(ring->along, vec3_dot(way, ring->along)));
    /* behind an arm that swings back is above it */
    return vec3_scale(square, BAG_FALLS_BACK * flat_m(ring) * shape_smooth(0.45f, 0.05f, square.z));
}

static void find_bends(SleeveArm *arm) {
    for (int32_t row = 1; row < SLEEVE_RINGS - 1; row++) {
        const SleeveRing *before = &arm->ring[row - 1], *after = &arm->ring[row + 1];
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
        const Vec3 held =
            t < arm->elbow
                ? vec3_lerp(shoulder, elbow, lerpf(SLEEVE_SEAM_ON_ARM, 1, t / arm->elbow))
                : vec3_lerp(elbow, wrist, (t - arm->elbow) / (1 - arm->elbow));
        bag[col] = vec3_sub(hem, held);
        bag[col].z *= bag[col].z > 0 ? BAG_FLIES_UP : 1;
    }
    ease_bag(straight, bag, cols);
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
        SleeveRing *ring = &arm->ring[row];
        const Vec3 hangs = shape_way(bag, cols, ring->share);
        const float along_m = vec3_dot(hangs, ring->along);
        const float by_hand = shape_smooth(BAG_ROUND_FROM, 1, ring->share);
        const float long_ = BAG_LONG * shape_smooth(-0.08f, 0.34f, ring->share) *
                            (1 - (1 - BAG_CORNER) * by_hand * by_hand);
        /* it may trail behind along the arm, but never lie over her hand */
        const float folds = arm->bent * shape_smooth(0.2f, 0.7f, -ring->along.z);
        const float trails_m = clampf(along_m, -trails_most_m(arm, ring->share),
                                      lerpf(0.01f, BAG_DROOPS_M, folds));
        const Vec3 off = vec3_add(
            out_of_crook(arm, ring, vec3_sub(hangs, vec3_scale(ring->along, along_m))),
            vec3_scale(falls_behind(&drape->pose->axes[TURNS_WITH_CHEST], side, ring),
                       1 - arm->bent));
        /* beside an arm that hangs down its weight draws it close */
        const float widest_m =
            lerpf(BAG_WIDEST_M, BAG_HANGING_M, shape_smooth(0.5f, 1, -ring->along.z)) *
            lerpf(1, BAG_BY_BENT, folds);
        const float off_m = vec3_len(off);
        const float stays = widest_m * (1 - expf(-off_m / widest_m)) / fmaxf(off_m, 1e-6f);
        ring->bag =
            vec3_scale(vec3_add(vec3_scale(off, stays), vec3_scale(ring->along, trails_m)), long_);
    }
}

/* What hangs from the upper arm along a folded forearm is caught in the fold: left hanging it was a
 * tongue before her elbow. */
static Vec3 out_of_crook(const SleeveArm *arm, const SleeveRing *ring, Vec3 off) {
    const Vec3 fore = arm->ring[SLEEVE_RINGS - 1].along;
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
    const ArmRound round = look_round(chest, side, arm);
    float rest[SLEEVE_RINGS], turns[SLEEVE_RINGS];
    find_rest(round.under, round.aside, arm->since_s, memory ? memory->rest[side] : NULL, rest);
    float turn = rest[SLEEVE_RINGS - 1];
    for (int32_t row = SLEEVE_RINGS - 1; row >= 0; row--) { /* the bag is longest by her hand */
        SleeveRing *ring = &arm->ring[row];
        const float to = atan2f(round.drawn.y + vec3_dot(ring->bag, round.aside[row]),
                                round.drawn.x + vec3_dot(ring->bag, round.under[row]));
        float own = turn + half_turns(to - turn);
        if (arm->since_s >= 0) {
            const Vec3 was =
                turned_with(memory->along[side][row], ring->along, memory->down[side][row]);
            const float is =
                atan2f(vec3_dot(was, round.aside[row]), vec3_dot(was, round.under[row]));
            const float before = memory->turn[side][row];
            const float round_m = SLEEVE_BY_SEAM_M + vec3_len(memory->bag[side][row]);
            const float from = before + half_turns(is - before), eases = arrives_by(arm->since_s);
            const float most_rad = TURNS_MPS / round_m * arm->since_s;
            const float goes = follows(from, to, rest[row], most_rad, eases);
            /* cloth has weight: it does not turn round from one step to the next */
            float *turns_radps = &memory->turns[side][row];
            *turns_radps = lerpf(*turns_radps, (goes - from) / fmaxf(arm->since_s, 1e-4f), eases);
            own = from + *turns_radps * arm->since_s;
            const float whole = follows(from, to, rest[row], TAU_F, 1), hair = HAIR_M / round_m;
            if (fabsf(whole - from) < hair && fabsf(own - from) < hair) {
                own = whole;
                *turns_radps = 0;
            }
        }
        turn = row == SLEEVE_RINGS - 1 ? own
                                       : clampf(own, turn - RING_TURNS_RAD, turn + RING_TURNS_RAD);
        const float free = fminf(2 * ring->share, 1);
        const float most = lerpf(SEAM_TURNS_RAD, WOUND_RAD, free);
        turn = clampf(turn, free * rest[row] - most, free * rest[row] + most);
        ring->down = vec3_add(vec3_scale(round.under[row], cosf(turn)),
                              vec3_scale(round.aside[row], sinf(turn)));
        turns[row] = turn;
    }
    turn_bags(turns, side, memory, arm);
}

static ArmRound look_round(const BodyAxes *chest, int32_t side, const SleeveArm *arm) {
    const Vec3 falls = vec3_norm(vec3_add(chest->up, vec3_scale(chest->fwd, 0.5f)));
    Vec3 way = under_arm(chest, side, arm->ring[0].along);
    ArmRound round = { .drawn = { 0, 0 } };
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
        const Vec3 along = arm->ring[row].along, bag = arm->ring[row].bag;
        way = vec3_norm(vec3_sub(way, vec3_scale(along, vec3_dot(way, along))));
        round.under[row] = way;
        round.aside[row] = vec3_cross(along, way);
        round.drawn.x += vec3_dot(bag, round.under[row]) / SLEEVE_RINGS;
        round.drawn.y += vec3_dot(bag, round.aside[row]) / SLEEVE_RINGS;
    }
    round.drawn.x -= BAG_FIRM_M * vec3_dot(falls, round.under[0]);
    round.drawn.y -= BAG_FIRM_M * vec3_dot(falls, round.aside[0]);
    return round;
}

/* and what hangs goes with its ring */
static void turn_bags(const float *turns, int32_t side, SleeveMemory *memory, SleeveArm *arm) {
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
        SleeveRing *ring = &arm->ring[row];
        ring->bag = vec3_scale(ring->bag, 1 - TWIST_GATHERS * twisted(turns, row));
        const float least_m = flat_m(ring) * lerpf(1, 0.4f, arm->bent);
        lead_bag(ring, least_m, memory ? &memory->bag[side][row] : NULL, arm->since_s);
        if (memory) {
            memory->turn[side][row] = turns[row];
            memory->turns[side][row] *= arm->since_s >= 0;
            memory->along[side][row] = ring->along;
            memory->down[side][row] = ring->down;
        }
    }
}

/* While the cloth changes sides some rings are gathered and their neighbours full: that cut a notch
 * into the sleeve. Each hangs as those round it do, against its own ring. */
static void even_out(SleeveArm *arm) {
    Vec3 bag[SLEEVE_RINGS];
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
        const SleeveRing *ring = &arm->ring[row];
        bag[row] = (Vec3){ vec3_dot(ring->bag, ring->down),
                           vec3_dot(ring->bag, vec3_cross(ring->along, ring->down)),
                           vec3_dot(ring->bag, ring->along) };
    }
    for (int32_t row = 1; row < SLEEVE_RINGS - 1; row++) {
        const int32_t to_end = row < SLEEVE_RINGS - 1 - row ? row : SLEEVE_RINGS - 1 - row;
        const int32_t reach = to_end < EVEN_ROWS ? to_end : EVEN_ROWS;
        Vec3 sum = { 0, 0, 0 };
        float weights = 0;
        for (int32_t i = -reach; i <= reach; i++) {
            const float weight = (float)(reach + 1 - abs(i));
            sum = vec3_add(sum, vec3_scale(bag[row + i], weight));
            weights += weight;
        }
        SleeveRing *ring = &arm->ring[row];
        sum = vec3_scale(sum, 1 / weights);
        ring->bag = vec3_add(vec3_scale(ring->along, sum.z),
                             vec3_add(vec3_scale(ring->down, sum.x),
                                      vec3_scale(vec3_cross(ring->along, ring->down), sum.y)));
    }
}

/* 0..1: cloth that hangs to one side here and to the other a little farther on is drawn together */
static float twisted(const float *turns, int32_t row) {
    const int32_t before = row > TWIST_ROWS ? row - TWIST_ROWS : 0;
    const int32_t after = row < SLEEVE_RINGS - TWIST_ROWS ? row + TWIST_ROWS : SLEEVE_RINGS - 1;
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
    for (int32_t row = 0; row < SLEEVE_RINGS; row++) {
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
static float follows(float turn, float to, float rest, float most_rad, float arrives) {
    float goal = turn + half_turns(to - turn);
    goal -= fabsf(goal - rest) > OVER_TOP_RAD ? copysignf(TAU_F, goal - rest) : 0;
    return turn + clampf(arrives * (goal - turn), -most_rad, most_rad);
}

/* the share of what is left of its way that it goes at most in that time */
static float arrives_by(float since_s) {
    return 1 - expf(-since_s / ARRIVES_S);
}

/* The bag goes round the arm with its ring, never through it: it hangs the way it is blown as far
 * as the ring looks there, and by the ring when that looks the other way. What it does against its
 * ring takes time too: from `was`, and no faster than BLOWN_MPS (`since_s` below 0: at once). */
static void lead_bag(SleeveRing *ring, float least_m, Vec3 *was, float since_s) {
    const Vec3 square = vec3_cross(ring->along, ring->down);
    const float x = vec3_dot(ring->bag, ring->down), y = vec3_dot(ring->bag, square);
    const float whole_m = hypotf(x, y), off = y / fmaxf(whole_m, 1e-6f); /* 0 behind it too */
    /* falling past the arm from one side to the other it is gathered close to it */
    const float long_m = whole_m * shape_smooth(-1, 0.2f, x / fmaxf(whole_m, 1e-6f));
    Vec3 bag = { long_m * cosf(off), long_m * sinf(off), vec3_dot(ring->bag, ring->along) };
    /* what flies up against the rest of the sleeve would draw its lower edge through her arm */
    bag.x = fmaxf(bag.x, BAG_OFF_ARM * fmaxf(-bag.z, 0));
    /* where the arm points down it has nowhere to hang, and yet is as wide as it was sewn */
    bag.x = fmaxf(bag.x, least_m);
    if (was && since_s >= 0) {
        const Vec3 way = vec3_sub(bag, *was);
        const float left_m = vec3_len(way), arrives = left_m < HAIR_M ? 1 : arrives_by(since_s);
        const float most_m = left_m < HAIR_M ? left_m : BLOWN_MPS * since_s;
        bag = vec3_add(*was, vec3_scale(way, fminf(most_m / fmaxf(left_m, 1e-6f), arrives)));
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
