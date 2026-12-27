/* What a blade does to a culm: through, notched, or only struck. */
#include <math.h>
#include <string.h>

#include "bamboo_fall.h"
#include "fnv.h"
#include "hash.h"

#define NEAR_BLADE_M 0.3f   /* the foot of what was struck is so near to the place at most */
#define FACE_STEEPEST 0.3f  /* the least height of the way square to a cut: 72 degrees */
#define LEAST_PIECE_M 0.12f /* thinner slices are not worth a part of their own */
#define END_SHARE 0.25f     /* of a pole moves with its end when that alone is pushed */
#define DRAGGED_MOST 0.1f   /* of the speed of the blade: it only slides along the face */
#define BREAKS_AT 0.7f      /* of its wall gone, its own weight does the rest; estimated */
#define NOTCHED_LEAST 0.15f /* of what a whole culm needs: so much is always left */
/* It lets go in the step of the cut; of several one after the other, as the blade came by. */
#define WAITS_STEPS 1
#define WAITS_MORE_STEPS 2 /* for each that still waits */
#define SHAKEN_LEAVES 7
#define CUT_LEAVES 5
#define CROWN_WIDE_M 1.1f
#define LEAF_M 0.11f

typedef struct { /* where a culm is cut: so high on its axis, and the way square to it */
    float up_m;
    Vec3 face;
} BladePlane;

static int32_t culm_of(const Bamboo *bamboo, ColliderId collider, Vec3 at);
static bool sever(Bamboo *bamboo, int32_t i, Colliders *colliders, const BladeThrough *cut);
static BambooPart *new_part(Bamboo *bamboo, Colliders *colliders);
static void make_part(Bamboo *bamboo, Colliders *colliders, int32_t i, const BladePlane *cut);
static void wake_near(Bamboo *bamboo, Colliders *colliders, const BambooCulm *culm);
static void stand_as_stump(Bamboo *bamboo, int32_t i, Colliders *colliders);
static void notch(Colliders *colliders, const BambooCulm *culm);
static float paid_share(const BambooCulm *culm, Vec3 face);
static BambooPart *newest_part(Bamboo *bamboo);
static void drag_along(BambooPart *part, Vec3 blade_mps, float kg);
static void tell(Bamboo *bamboo, int32_t i, BambooBlow kind, Vec3 at, float joules);
static void give_way(Bamboo *bamboo, int32_t i, float up_m, Vec3 push_ns);
static void shake(const Bamboo *bamboo, int32_t i, int32_t leaves, const BambooAround *around);
static void note_cut(Bamboo *bamboo, int32_t i);

void bamboo_feel_blade(Bamboo *bamboo, Colliders *colliders, const BladeStrike *strike,
                       Vec3 blade_mps, const BambooAround *around) {
    const float per_mps2 = 1 / fmaxf(vec3_dot(blade_mps, blade_mps), 1);
    for (int32_t k = 0; k < strike->through_count; k++) {
        const BladeThrough *cut = &strike->through[k];
        const int32_t i = culm_of(bamboo, cut->collider, cut->at);
        if (i < 0) {
            continue;
        }
        BambooCulm *culm = &bamboo->culms[i];
        culm->paid_j += cut->energy_j;
        if (cut->is_out) {
            const float paid_j = culm->paid_j;
            const bool parts = (cut->is_severed || paid_share(culm, cut->normal) > BREAKS_AT) &&
                               sever(bamboo, i, colliders, cut);
            if (parts) {
                drag_along(newest_part(bamboo), blade_mps, paid_j * per_mps2);
            } else {
                notch(colliders, culm);
            }
            tell(bamboo, i, parts ? BAMBOO_CUT : BAMBOO_NOTCH, cut->at, paid_j);
            shake(bamboo, i, CUT_LEAVES, around);
        }
        note_cut(bamboo, i);
    }
    const bool stops = strike->kind == STRIKE_STUCK || strike->kind == STRIKE_THROWN;
    const int32_t i = stops ? culm_of(bamboo, strike->collider, strike->at) : -1;
    if (i >= 0) {
        /* all the momentum that a mass of 2 E / v^2 has */
        const Vec3 push_ns = vec3_scale(blade_mps, 2 * strike->energy_j * per_mps2);
        give_way(bamboo, i, strike->at.z - bamboo->culms[i].ground_m, push_ns);
        notch(colliders, &bamboo->culms[i]);
        tell(bamboo, i, BAMBOO_NOTCH, strike->at, strike->energy_j);
        shake(bamboo, i, SHAKEN_LEAVES, around);
    }
}

/* of all the wall that a cut in that plane has to go through */
static float paid_share(const BambooCulm *culm, Vec3 face) {
    const float round_m2 = PI_F * culm->radius_m * culm->radius_m;
    return culm->paid_j * fmaxf(fabsf(face.z), FACE_STEEPEST) /
           (SURFACE_BAMBOO.cut_j_per_m2 * round_m2);
}

static BambooPart *newest_part(Bamboo *bamboo) {
    return &bamboo->parts[(bamboo->parts_made - 1) % BAMBOO_PARTS];
}

/* A force that does the work E at the speed v leaves the push E / v. kg: E / v^2. A rod that is pushed
 * at its end turns: that end goes with the push, the other one half as fast against it. */
static void drag_along(BambooPart *part, Vec3 blade_mps, float kg) {
    float all_kg = 0;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        all_kg += part->kg[n];
    }
    const float share = fminf(kg / (END_SHARE * all_kg), DRAGGED_MOST);
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const float turns = 1 - 1.5f * (float)n / (BAMBOO_PART_NODES - 1);
        part->vel[n] = vec3_add(part->vel[n], vec3_scale(blade_mps, share * turns));
    }
}

static void tell(Bamboo *bamboo, int32_t i, BambooBlow kind, Vec3 at, float joules) {
    bamboo_note(bamboo, (BambooKnock){ .kind = kind,
                                       .at_m = at,
                                       .speed_mps = sqrtf(joules),
                                       .radius_m = bamboo->culms[i].radius_m });
}

void bamboo_shed(const BambooAround *around, const Vec3 crown[2], int32_t count, uint32_t seed) {
    for (int32_t i = 0; i < count; i++) {
        const Vec3 off = { hash_unit(i, 1, seed) - 0.5f, hash_unit(i, 2, seed) - 0.5f,
                           hash_unit(i, 3, seed) - 0.7f };
        const Vec3 from = vec3_lerp(crown[0], crown[1], hash_unit(i, 4, seed));
        const float turn = TAU_F * hash_unit(i, 5, seed);
        clippings_add(around->leaves,
                      &(Clipping){ .at = vec3_add(from, vec3_scale(off, CROWN_WIDE_M)),
                                   .vel_mps = off,
                                   .way = { cosf(turn), sinf(turn), 0 },
                                   .spin_rad_s = { -6 * sinf(turn), 6 * cosf(turn), 0 },
                                   .length_m = LEAF_M * (0.7f + 0.6f * hash_unit(i, 6, seed)),
                                   .cut_day = around->calendar_day });
    }
}

/* -1: no bamboo */
static int32_t culm_of(const Bamboo *bamboo, ColliderId collider, Vec3 at) {
    const int32_t x0 = floor_to_i32((at.x - NEAR_BLADE_M) / BAMBOO_TILE_M);
    const int32_t x1 = floor_to_i32((at.x + NEAR_BLADE_M) / BAMBOO_TILE_M);
    const int32_t y0 = floor_to_i32((at.y - NEAR_BLADE_M) / BAMBOO_TILE_M);
    const int32_t y1 = floor_to_i32((at.y + NEAR_BLADE_M) / BAMBOO_TILE_M);
    for (int32_t row = y0; row <= y1 && bamboo->count > 0 && collider != COLLIDER_NONE; row++) {
        const BambooRun run = bamboo_run(bamboo, row, x0, x1);
        for (int32_t i = run.from; i < run.to; i++) {
            if (bamboo->culms[i].collider == collider) {
                return i;
            }
        }
    }
    return -1;
}

/* false when so near to its end that nothing would come off */
static bool sever(Bamboo *bamboo, int32_t i, Colliders *colliders, const BladeThrough *cut) {
    BambooCulm *culm = &bamboo->culms[i];
    Vec3 face = cut->normal;
    face.z = fmaxf(face.z, FACE_STEEPEST);
    face = vec3_norm(face);
    const Vec2 lean = { bamboo->lean_x[i], bamboo->lean_y[i] };
    const float top_m = culm->cut_m > 0 ? culm->cut_m : culm->height_m;
    float up_m = cut->at.z - culm->ground_m;
    for (int32_t round = 0; round < 2; round++) { /* where the plane of the cut meets the axis */
        const Vec3 axis =
            vec3_add(bamboo_foot(culm), bamboo_axis(culm, lean, up_m / culm->height_m));
        const Vec3 off = vec3_sub(cut->at, axis);
        up_m += vec3_dot(off, face) / face.z;
    }
    if (up_m < LEAST_PIECE_M || up_m > top_m - LEAST_PIECE_M) {
        return false;
    }
    wake_near(bamboo, colliders, culm);
    make_part(bamboo, colliders, i, &(BladePlane){ up_m, face });
    culm->cut_m = up_m;
    culm->cut_face = face;
    culm->paid_j = 0;
    stand_as_stump(bamboo, i, colliders);
    return true;
}

static BambooPart *new_part(Bamboo *bamboo, Colliders *colliders) {
    BambooPart *to = &bamboo->parts[bamboo->parts_made++ % BAMBOO_PARTS];
    bamboo_part_wake(to, colliders); /* the oldest goes, and what she could tread on with it */
    memset(to, 0, sizeof *to);
    return to;
}

static void make_part(Bamboo *bamboo, Colliders *colliders, int32_t i, const BladePlane *cut) {
    const BambooCulm *culm = &bamboo->culms[i];
    const float high_m = culm->height_m;
    for (int32_t k = 0; k < bamboo_parts_count(bamboo); k++) { /* what still stood on it */
        bamboo->parts[k].on_stump &= bamboo->parts[k].culm.seed != culm->seed;
    }
    int32_t waiting = 0;
    for (int32_t k = 0; k < bamboo_parts_count(bamboo); k++) {
        waiting += bamboo->parts[k].waits_steps > 0;
    }
    BambooPart *part = new_part(bamboo, colliders);
    part->waits_steps = WAITS_STEPS + WAITS_MORE_STEPS * waiting;
    part->is_asleep = true;
    part->culm = *culm;
    part->from = cut->up_m / high_m;
    part->to = culm->cut_m > 0 ? culm->cut_m / high_m : 1;
    part->top_face = culm->cut_m > 0 ? culm->cut_face : (Vec3){ 0, 0, 1 };
    part->culm.cut_m = cut->up_m;
    part->culm.cut_face = cut->face;
    part->on_stump = true;
    part->lean = (Vec2){ bamboo->lean_x[i], bamboo->lean_y[i] };
    part->rate = (Vec2){ bamboo->rate_x[i], bamboo->rate_y[i] };
    const float step = (part->to - part->from) / (BAMBOO_PART_NODES - 1);
    part->long_m = step * high_m;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const float s = part->from + step * (float)n;
        const float aside_m = bamboo_aside_m(high_m, s * high_m);
        const bool is_end = n == 0 || n == BAMBOO_PART_NODES - 1;
        part->at[n] = part->was[n] = bamboo_axis(culm, part->lean, s);
        part->vel[n] = (Vec3){ aside_m * part->rate.x, aside_m * part->rate.y, 0 };
        part->kg[n] = bamboo_kg_per_m(culm, s) * part->long_m * (is_end ? 0.5f : 1);
        part->soft[n] = part->long_m * part->long_m * part->long_m / bamboo_stiffness_nm2(culm, s);
    }
    for (int32_t n = 1; n < BAMBOO_PART_NODES - 1; n++) {
        part->bent[n] =
            vec3_sub(vec3_add(part->at[n - 1], part->at[n + 1]), vec3_scale(part->at[n], 2));
    }
}

/* what may lean against a culm that is cut */
static void wake_near(Bamboo *bamboo, Colliders *colliders, const BambooCulm *culm) {
    for (int32_t i = 0; i < bamboo_parts_count(bamboo); i++) {
        BambooPart *part = &bamboo->parts[i];
        const Vec2 off = { culm->x_m - part->culm.x_m, culm->y_m - part->culm.y_m };
        if (vec2_len(off) < part->culm.height_m + 1) {
            bamboo_part_wake(part, colliders);
        }
    }
}

/* It does not sway and knocks at nothing. What it was stays in `colliders` as long as nobody adds
 * something: the new one goes first. */
static void stand_as_stump(Bamboo *bamboo, int32_t i, Colliders *colliders) {
    BambooCulm *culm = &bamboo->culms[i];
    const float slant = vec2_len((Vec2){ culm->cut_face.x, culm->cut_face.y }) / culm->cut_face.z;
    const float level_m = fmaxf(culm->cut_m - slant * culm->radius_m, LEAST_PIECE_M);
    const Shape shape = shape_post((Vec3){ culm->x_m, culm->y_m, culm->ground_m - culm->radius_m },
                                   culm->radius_m, level_m + culm->radius_m);
    const ColliderId stump = colliders_add(colliders, &shape, &SURFACE_BAMBOO);
    colliders_remove(colliders, culm->collider);
    culm->collider = stump;
    bamboo->mobility[i] = bamboo->spring[i] = bamboo->push[i] = 0;
    bamboo->rate_x[i] = bamboo->rate_y[i] = 0;
}

/* The next cut finds the less to do. ponytail: at any height, not only in the notch; keep the
 * heights of the notches when she can choose where she strikes */
static void notch(Colliders *colliders, const BambooCulm *culm) {
    const float left = fmaxf(1 - paid_share(culm, (Vec3){ 0, 0, 1 }), NOTCHED_LEAST);
    colliders->items[culm->collider].surface.cut_j_per_m2 = left * SURFACE_BAMBOO.cut_j_per_m2;
}

/* A push at a height sets the whole culm swinging in its own first way. */
static void give_way(Bamboo *bamboo, int32_t i, float up_m, Vec3 push_ns) {
    const BambooCulm *culm = &bamboo->culms[i];
    const float turns =
        bamboo_aside_m(culm->height_m, clampf(up_m, 0, culm->height_m)) * bamboo->mobility[i];
    bamboo->rate_x[i] += turns * push_ns.x;
    bamboo->rate_y[i] += turns * push_ns.y;
}

static void shake(const Bamboo *bamboo, int32_t i, int32_t leaves, const BambooAround *around) {
    const BambooCulm *culm = &bamboo->culms[i];
    if (bamboo_is_shoot(culm)) {
        return;
    }
    const Vec2 lean = { bamboo->lean_x[i], bamboo->lean_y[i] };
    const Vec3 foot = bamboo_foot(culm);
    const Vec3 crown[2] = { vec3_add(foot, bamboo_axis(culm, lean, culm->leaf_from)),
                            vec3_add(foot, bamboo_axis(culm, lean, 1)) };
    bamboo_shed(around, crown, leaves, hash_u32(culm->seed + bamboo->step));
}

static void note_cut(Bamboo *bamboo, int32_t i) {
    const BambooCulm *culm = &bamboo->culms[i];
    const float now[] = { culm->cut_m, culm->cut_face.x, culm->cut_face.y, culm->cut_face.z,
                          culm->paid_j };
    bamboo->cuts_hash = fnv1a_bytes(bamboo->cuts_hash, &i, sizeof i);
    bamboo->cuts_hash = fnv1a_bytes(bamboo->cuts_hash, now, sizeof now);
}
