#include "bamboo_fall.h"

#include <math.h>
#include <string.h>

#include "bamboo_fall_parts.h"
#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

/* A step is so many short ones, each solved once (Macklin and others 2019, "Small Steps in Physics
 * Simulation"): at 20 m/s, the most that a crown of 15 m comes down with, 4 cm of way in each. */
#define SHORT_STEPS 8
#define LENGTH_ROUNDS 2
#define BENDS_BACK_S                                                                         \
    0.6f              /* what its own weight had bent goes straight in some such time; taste \
                       */
#define DAMPS_S 0.02f /* of the bending: some 8 % of the critical at 1 Hz, wood and twigs */
/* tables have 0.25 to 0.6 for wood on wood; a fresh cut by a sharp blade is smooth and wet with sap.
 * With more a top stands on a face of 20 degrees as if nobody had cut it */
#define FACE_GRIP 0.3f
#define SOIL_GRIP 0.55f
/* The leaves in the air: as DRAG_M2_PER_M in bamboo_beam.c for a culm of 11 cm, and as much less
 * as it is thinner */
#define DRAG_M2_PER_M 0.36f
#define DRAG_RADIUS_M 0.055f
#define CROWN_WIND 0.54f      /* as in bamboo_sway.c, */
#define CROWN_M 8.0f          /* so high up; under it there is less, at the ground none */
#define LIES_ON_TWIGS_M 0.10f /* so high its twigs hold a crown off the ground; estimated */
/* It sleeps when no place of it has come farther than this in so many steps: it may tremble. */
#define STILL_M 0.03f
#define SLEEPS_STEPS 45
#define STEP_APART_M 0.16f
#define STEP_LEAST_M 0.02f
#define THUD_MPS 1.0f
#define SHEDS_FROM_MPS 2.5f /* a crown through the air, or that hits something, loses leaves */
#define SHEDS_EVERY 5       /* steps */
#define THUD_LEAVES 6

static bool goes_now(BambooPart *part);
static void carry_her(BambooPart *part, Colliders *colliders, const Terrain *terrain);
static void begin(Falling *of, BambooPart *part);
static void find_where(Falling *of);
static void short_step(Falling *all, int32_t count, Bamboo *bamboo, const BambooAround *around,
                       float dt_s);
static void fly(Falling *of, const BambooAround *around, float dt_s);
static float held_by_face(const BambooPart *part, Vec2 *out_way);
static void bend(Falling *of, float dt_s);
static void keep_length(BambooPart *part);
static void rest_on_face(Falling *of);
static void rest_on_ground(Falling *of, const Terrain *terrain, float dt_s);
static void turn_what_is_bent(BambooPart *part, Vec3 was_way, float dt_s);
static void end(Falling *of, Bamboo *bamboo, const BambooAround *around);
static Vec3 way_of(const BambooPart *part);
static bool are_near(const Falling *a, const Falling *b);

void bamboo_fall_step(Bamboo *bamboo, Colliders *colliders, const BambooAround *around,
                      float dt_s) {
    Falling all[BAMBOO_PARTS];
    int32_t count = 0, awake = 0;
    for (int32_t i = 0; i < bamboo_parts_count(bamboo); i++) { /* first those that move */
        awake += goes_now(&bamboo->parts[i]);
    }
    if (awake == 0) {
        return;
    }
    for (int32_t sleeps = 0; sleeps < 2; sleeps++) {
        for (int32_t i = 0; i < bamboo_parts_count(bamboo); i++) {
            if (bamboo->parts[i].is_asleep == (sleeps == 1)) {
                begin(&all[count++], &bamboo->parts[i]);
            }
        }
    }
    Vec3 way[BAMBOO_PARTS];
    for (int32_t i = 0; i < awake; i++) {
        fall_find_near(&all[i], bamboo, colliders, around->her);
        way[i] = way_of(all[i].part);
    }
    for (int32_t i = 0; i < SHORT_STEPS; i++) {
        short_step(all, count, bamboo, around, dt_s / SHORT_STEPS);
    }
    for (int32_t i = 0; i < awake; i++) {
        turn_what_is_bent(all[i].part, way[i], dt_s);
        end(&all[i], bamboo, around);
    }
    for (int32_t i = 0; i < count; i++) { /* laid down, or struck by what moves */
        BambooPart *part = all[i].part;
        if (part->is_asleep && part->step_count == 0 && part->waits_steps == 0) {
            carry_her(part, colliders, around->terrain);
        } else if (!part->is_asleep && part->step_count > 0) {
            bamboo_part_wake(part, colliders);
        }
    }
}

/* the end of its wait counts down here */
static bool goes_now(BambooPart *part) {
    if (part->waits_steps > 0 && --part->waits_steps == 0) {
        part->is_asleep = false;
    }
    return !part->is_asleep;
}

void bamboo_part_wake(BambooPart *part, Colliders *colliders) {
    for (int32_t i = 0; i < part->step_count; i++) {
        colliders_remove(colliders, part->steps[i]);
    }
    part->step_count = 0;
    part->still_steps = 0;
    part->is_asleep = part->waits_steps > 0;
}

/* Colliders stand upright, so what lies is a row of low round blocks along it, as high as it is:
 * she steps onto it and over it. Its thin end and what hangs in the air she brushes aside. */
static void carry_her(BambooPart *part, Colliders *colliders, const Terrain *terrain) {
    const float long_m = part->long_m * FALL_PIECES;
    const Vec3 foot = bamboo_foot(&part->culm);
    for (int32_t i = 0; i < BAMBOO_PART_STEPS && (float)i * STEP_APART_M < long_m; i++) {
        const float along = (float)i * STEP_APART_M / part->long_m;
        const int32_t n = (int32_t)along;
        const Vec3 at = vec3_add(foot, vec3_lerp(part->at[n], part->at[n + 1], along - (float)n));
        const float s = lerpf(part->from, part->to, along / FALL_PIECES);
        const float radius_m = bamboo_radius_m(&part->culm, s * part->culm.height_m);
        const float ground_m = terrain_height(terrain, at.x, at.y);
        if (radius_m < STEP_LEAST_M || at.z - radius_m > ground_m + LIES_ON_TWIGS_M + STEP_LEAST_M) {
            continue;
        }
        const Vec3 under = { at.x, at.y, ground_m - radius_m };
        const Shape block =
            shape_post(under, fmaxf(radius_m, STEP_APART_M / 2), at.z + radius_m - under.z);
        const ColliderId id = colliders_add(colliders, &block, &SURFACE_BAMBOO);
        if (id != COLLIDER_NONE) {
            part->steps[part->step_count++] = id;
        }
    }
}

uint32_t bamboo_parts_hash(const Bamboo *bamboo, uint32_t hash) {
    hash = fnv1a_bytes(hash, &bamboo->parts_made, sizeof bamboo->parts_made);
    for (int32_t i = 0; i < bamboo_parts_count(bamboo); i++) {
        const BambooPart *part = &bamboo->parts[i];
        const uint8_t flags = (uint8_t)(part->on_stump | part->is_asleep << 1);
        const float form[] = { part->from, part->to, part->culm.x_m, part->culm.y_m };
        hash = fnv1a_bytes(hash, &flags, sizeof flags);
        hash = fnv1a_bytes(hash, &part->still_steps, sizeof part->still_steps);
        hash = fnv1a_bytes(hash, &part->waits_steps, sizeof part->waits_steps);
        hash = fnv1a_bytes(hash, form, sizeof form);
        hash = fnv1a_bytes(hash, part->at, sizeof part->at);
        hash = fnv1a_bytes(hash, part->vel, sizeof part->vel);
        hash = fnv1a_bytes(hash, part->bent, sizeof part->bent);
        hash = fnv1a_bytes(hash, part->still_at, sizeof part->still_at);
    }
    return hash;
}

static void begin(Falling *of, BambooPart *part) {
    of->part = part;
    of->foot = bamboo_foot(&part->culm);
    of->hits_ground_mps = 0;
    of->near_count = 0;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const float s = lerpf(part->from, part->to, (float)n / FALL_PIECES);
        of->radius_m[n] = bamboo_radius_m(&part->culm, s * part->culm.height_m);
        part->was[n] = part->at[n];
    }
    find_where(of);
}

static void find_where(Falling *of) {
    const BambooPart *part = of->part;
    of->min = of->max = bamboo_part_at(part, 0);
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const Vec3 at = bamboo_part_at(part, n);
        const float far_m = 0.3f + vec3_len(part->vel[n]) / 60;
        of->min = (Vec3){ fminf(of->min.x, at.x - far_m), fminf(of->min.y, at.y - far_m),
                          fminf(of->min.z, at.z - far_m) };
        of->max = (Vec3){ fmaxf(of->max.x, at.x + far_m), fmaxf(of->max.y, at.y + far_m),
                          fmaxf(of->max.z, at.z + far_m) };
    }
}

static void short_step(Falling *all, int32_t count, Bamboo *bamboo, const BambooAround *around,
                       float dt_s) {
    for (int32_t i = 0; i < count; i++) {
        memcpy(all[i].before, all[i].part->at, sizeof all[i].before);
        if (!all[i].part->is_asleep) {
            fly(&all[i], around, dt_s);
            bend(&all[i], dt_s);
            keep_length(all[i].part);
        }
    }
    for (int32_t i = 0; i < count && !all[i].part->is_asleep; i++) {
        for (int32_t k = i + 1; k < count; k++) {
            if (are_near(&all[i], &all[k])) {
                fall_meet_each_other(&all[i], &all[k], bamboo, dt_s);
            }
        }
    }
    for (int32_t i = 0; i < count; i++) {
        BambooPart *part = all[i].part;
        if (part->is_asleep) {
            continue;
        }
        fall_meet_uprights(&all[i], bamboo, dt_s);
        rest_on_face(&all[i]);
        rest_on_ground(&all[i], around->terrain, dt_s);
        keep_length(part);
        for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
            part->vel[n] = vec3_scale(vec3_sub(part->at[n], all[i].before[n]), 1 / dt_s);
        }
    }
}

/* its weight, the air in its leaves, and the face it stands on */
static void fly(Falling *of, const BambooAround *around, float dt_s) {
    BambooPart *part = of->part;
    const Vec2 wind = wind_at_ref(around->wind, of->foot.x, of->foot.y);
    const float drag_m2 = DRAG_M2_PER_M * part->long_m * part->culm.radius_m / DRAG_RADIUS_M;
    Vec2 held = { 0, 0 };
    const float turns_back = part->on_stump ? held_by_face(part, &held) : 0;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const float s = lerpf(part->from, part->to, (float)n / FALL_PIECES);
        const float up_m = part->at[n].z - part->at[0].z;
        Vec3 vel = part->vel[n];
        vel.x += turns_back * up_m * held.x * dt_s;
        vel.y += turns_back * up_m * held.y * dt_s;
        vel.z -= GRAVITY_MPS2 * dt_s;
        if (s > part->culm.leaf_from) {
            const float blows = CROWN_WIND * clampf(part->at[n].z / CROWN_M, 0, 1);
            const Vec3 air = { blows * wind.x, blows * wind.y, 0 };
            const float per_m = 0.5f * AIR_DENSITY_KGM3 * drag_m2 / part->kg[n];
            const Vec3 through = vec3_sub(vel, air);
            vel = vec3_add(air, vec3_scale(through, 1 / (1 + per_m * vec3_len(through) * dt_s)));
        }
        part->at[n] = vec3_add(part->at[n], vec3_scale(vel, dt_s));
    }
}

/* It stands on a round face, not on a point: until its weight is over the rim that turns it back
 * upright as much as the weight tips it. Returns the turn, 1/s^2, and which way. */
static float held_by_face(const BambooPart *part, Vec2 *out_way) {
    float kg = 0, inertia_kgm2 = 0;
    Vec2 moment = { 0, 0 };
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const Vec3 off = vec3_sub(part->at[n], part->at[0]);
        moment = vec2_add(moment, vec2_scale((Vec2){ off.x, off.y }, part->kg[n]));
        kg += part->kg[n];
        inertia_kgm2 += part->kg[n] * off.z * off.z;
    }
    const float over_m = vec2_len(moment) / kg;
    if (over_m < 1e-6f || inertia_kgm2 <= 0) {
        return 0;
    }
    *out_way = vec2_scale(moment, -1 / (over_m * kg));
    return GRAVITY_MPS2 * kg * fminf(over_m, part->culm.radius_m) / inertia_kgm2;
}

/* Every three places in a row are drawn back to how they were bent: XPBD with the softness of the
 * wood and its damping. */
static void bend(Falling *of, float dt_s) {
    BambooPart *part = of->part;
    const float damps = DAMPS_S / dt_s;
    for (int32_t n = 1; n < FALL_PIECES; n++) {
        Vec3 *at = &part->at[n - 1];
        const Vec3 *before = &of->before[n - 1];
        const float gives[3] = { 1 / part->kg[n - 1], 1 / part->kg[n], 1 / part->kg[n + 1] };
        const Vec3 now = vec3_sub(vec3_add(at[0], at[2]), vec3_scale(at[1], 2));
        const Vec3 then = vec3_sub(vec3_add(before[0], before[2]), vec3_scale(before[1], 2));
        const Vec3 off =
            vec3_add(vec3_sub(now, part->bent[n]), vec3_scale(vec3_sub(now, then), damps));
        const float all =
            (1 + damps) * (gives[0] + 4 * gives[1] + gives[2]) + part->soft[n] / (dt_s * dt_s);
        const Vec3 pull = vec3_scale(off, -1 / all);
        at[0] = vec3_add(at[0], vec3_scale(pull, gives[0]));
        at[1] = vec3_add(at[1], vec3_scale(pull, -2 * gives[1]));
        at[2] = vec3_add(at[2], vec3_scale(pull, gives[2]));
    }
}

static void keep_length(BambooPart *part) {
    for (int32_t i = 0; i < LENGTH_ROUNDS * FALL_PIECES; i++) {
        const int32_t n = i % FALL_PIECES;
        const Vec3 way = vec3_sub(part->at[n + 1], part->at[n]);
        const float now_m = fmaxf(vec3_len(way), 1e-6f), a = 1 / part->kg[n],
                    b = 1 / part->kg[n + 1];
        const Vec3 pull = vec3_scale(way, (now_m - part->long_m) / (now_m * (a + b)));
        part->at[n] = vec3_add(part->at[n], vec3_scale(pull, a));
        part->at[n + 1] = vec3_sub(part->at[n + 1], vec3_scale(pull, b));
    }
}

/* Its lower end on the slant of the stump, until its middle is past the rim. */
static void rest_on_face(Falling *of) {
    BambooPart *part = of->part;
    if (!part->on_stump) {
        return;
    }
    const Vec3 face = part->culm.cut_face,
               middle = bamboo_axis(&part->culm, part->lean, part->from);
    const Vec3 off = vec3_sub(part->at[0], middle);
    const float over_m = vec3_dot(off, face), radius_m = of->radius_m[0];
    if (vec2_len((Vec2){ off.x, off.y }) > radius_m || over_m > 2 * radius_m) {
        part->on_stump = false;
        return;
    }
    if (over_m < 0) {
        const Vec3 way = vec3_sub(part->at[0], of->before[0]);
        const Vec3 slides = vec3_sub(way, vec3_scale(face, vec3_dot(way, face)));
        const float holds = fminf(FACE_GRIP * -over_m / fmaxf(vec3_len(slides), 1e-9f), 1);
        part->at[0] = vec3_sub(part->at[0], vec3_scale(face, over_m));
        part->at[0] = vec3_sub(part->at[0], vec3_scale(slides, holds));
    }
}

static void rest_on_ground(Falling *of, const Terrain *terrain, float dt_s) {
    BambooPart *part = of->part;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const TerrainSample land =
            terrain_sample(terrain, of->foot.x + part->at[n].x, of->foot.y + part->at[n].y);
        const float s = lerpf(part->from, part->to, (float)n / FALL_PIECES);
        const float lies_m = of->radius_m[n] + (s > part->culm.leaf_from ? LIES_ON_TWIGS_M : 0);
        const Vec3 up = vec3_norm((Vec3){ -land.slope_x, -land.slope_y, 1 });
        const float deep_m =
            ((float)(land.height_m - (double)of->foot.z) + lies_m - part->at[n].z) * up.z;
        if (deep_m <= 0) {
            continue;
        }
        const Vec3 way = vec3_sub(part->at[n], of->before[n]);
        const Vec3 slides = vec3_sub(way, vec3_scale(up, vec3_dot(way, up)));
        const float holds = fminf(SOIL_GRIP * deep_m / fmaxf(vec3_len(slides), 1e-9f), 1);
        const float hits_mps = -vec3_dot(way, up) / dt_s;
        if (hits_mps > of->hits_ground_mps) {
            of->hits_ground_mps = hits_mps;
            of->ground_at = bamboo_part_at(part, n);
        }
        part->at[n] = vec3_add(part->at[n], vec3_scale(up, deep_m));
        part->at[n] = vec3_sub(part->at[n], vec3_scale(slides, holds));
    }
}

/* how it is bent by itself turns with it, and dies away: it was the weight of its crown */
static void turn_what_is_bent(BambooPart *part, Vec3 was_way, float dt_s) {
    const Vec3 turns = vec3_cross(was_way, way_of(part));
    const float left = expf(-dt_s / BENDS_BACK_S);
    for (int32_t n = 1; n < FALL_PIECES; n++) {
        const Vec3 bent = part->bent[n];
        part->bent[n] = vec3_scale(vec3_add(bent, vec3_cross(turns, bent)), left);
    }
}

/* asleep once nothing of it moves; what it did on the way is told */
static void end(Falling *of, Bamboo *bamboo, const BambooAround *around) {
    BambooPart *part = of->part;
    bool is_still = !part->on_stump;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const Vec3 off = vec3_sub(part->at[n], part->still_at[n]);
        is_still = is_still && vec3_dot(off, off) < STILL_M * STILL_M;
    }
    part->still_steps = is_still ? part->still_steps + 1 : 0;
    if (!is_still) {
        memcpy(part->still_at, part->at, sizeof part->at);
    } else if (part->still_steps > SLEEPS_STEPS) {
        part->is_asleep = true;
        memset(part->vel, 0, sizeof part->vel);
    }
    const bool thuds = of->hits_ground_mps > THUD_MPS;
    if (thuds) {
        bamboo_note(bamboo, (BambooKnock){ .kind = BAMBOO_THUD,
                                           .at_m = of->ground_at,
                                           .speed_mps = of->hits_ground_mps,
                                           .radius_m = part->culm.radius_m });
    }
    if (part->to < 1 || bamboo_is_shoot(&part->culm)) {
        return;
    }
    const float tip_mps = vec3_len(part->vel[FALL_PIECES]);
    const uint32_t seed = hash_u32(part->culm.seed + bamboo->step);
    const bool sheds = tip_mps > SHEDS_FROM_MPS && bamboo->step % SHEDS_EVERY == 0;
    const Vec3 crown[2] = { bamboo_part_at(part, FALL_PIECES / 2),
                            bamboo_part_at(part, FALL_PIECES) };
    bamboo_shed(around, crown, (thuds ? THUD_LEAVES : 0) + sheds, seed);
}

static Vec3 way_of(const BambooPart *part) {
    return vec3_norm(vec3_sub(part->at[FALL_PIECES], part->at[0]));
}

static bool are_near(const Falling *a, const Falling *b) {
    return a->min.x < b->max.x && b->min.x < a->max.x && a->min.y < b->max.y &&
           b->min.y < a->max.y && a->min.z < b->max.z && b->min.z < a->max.z;
}
