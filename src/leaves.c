#include "leaves.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hero_body.h"
#include "fnv.h"
#include "hero_hat.h"
#include "leaves_parts.h"
#include "physics_constants.h"

#define NEW_SEASON_DAYS 3
#define FREE_M 0.30f        /* so high over what it lands on it begins to come to rest */
#define LOOKS_DOWN_EVERY 4  /* steps: what is under it */
#define SLICES 24           /* of the lying ones one is asked in a step whether the wind takes it */
#define HOP_FROM_MPS 6.5f   /* wind at 10 m that lifts the lightest; the last at twice that */
#define HOP_CHANCE 0.012f   /* at that wind, more by the cube */
#define HOLDS_MPS 1.0f      /* air close by that takes up the loosest; the last at 3.4 times */
#define WET_HOLDS 4.0f
#define WET_FROM 0.4f
#define FLOATS_S 240.0f     /* then it is full of water and sinks */
#define SAILS 0.025f        /* the share of the wind that something flat on water goes with */
#define RIVER_MPS 0.7f
#define RIVER_SLOPE 0.002f
#define PARTED_FROM_MPS 6.0f
#define BLADE_THICK_M 0.05f /* a leaf so near the way of the edge is met by it */
#define ON_HAT_MAX 3
#define HAT_NEAR_M 0.05f
#define HAT_LOSES_MPS 3.0f

typedef struct {
    bool is_worn;
    FormFrame frame;
    Vec3 apex;
    float her_mps;
} HatNow;

static HatNow hat_now(const Sim *sim);
static void fall(Leaves *leaves, Leaf *leaf, const Sim *sim, bool looks_down);
static void go(Leaves *leaves, Leaf *leaf, const Sim *sim, Vec3 by);
static bool rides_hat(Leaves *leaves, Leaf *leaf, const HatNow *hat);
static void take_seat(Leaf *leaf, const HatNow *hat, int32_t *count);
static bool float_on(Leaves *leaves, Leaf *leaf, const Sim *sim);
static void part(Leaves *leaves, int32_t nth, const SwordSweep *sweep);
static void take_up(Leaves *leaves, const Sim *sim);
static void lift(Leaves *leaves, int32_t nth, Vec3 mps);
static void drop_lying(Leaves *leaves, int32_t nth);
static LeafMark mark_at(const Leaf *leaf, float back_s);

Leaves *leaves_make(void) {
    Leaves *leaves = calloc(1, sizeof *leaves);
    struct LeafTops *tops = calloc(1, sizeof *tops);
    if (!leaves || !tops) {
        fprintf(stderr, "leaves: out of memory\n");
        free(leaves);
        free(tops);
        return NULL;
    }
    leaves->tops = tops;
    return leaves;
}

void leaves_free(Leaves *leaves) {
    if (leaves) {
        free(leaves->tops);
        free(leaves);
    }
}

void leaves_step(Leaves *leaves, const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const int32_t day = sim_clock(sim)->day_of_year;
    if (abs(day - leaves->day_of_year) > NEW_SEASON_DAYS) {
        leaves->flying_count = leaves->lying_count = 0;
        leaves->lying_changes++;
        memset(leaves->sown, 0, sizeof leaves->sown);
    }
    leaves->day_of_year = day;
    leaves->step++;
    leaf_tops_follow(leaves->tops, sim, (Vec2){ her.x, her.y });
    leaf_whirls_step(leaves, sim);
    take_up(leaves, sim);
    const HatNow hat = hat_now(sim);
    const SwordSweep *sweep = &sim->sword.sweep;
    int32_t on_hat = 0, afloat = 0, fresh = 0;
    for (int32_t i = leaves->flying_count - 1; i >= 0; i--) {
        Leaf *leaf = &leaves->flying[i];
        leaf->prev = leaf->at;
        leaf->prev_free = leaf->free;
        leaf->age_s += SIM_DT_S;
        bool stays = true;
        if (leaf->state == LEAF_ON_HAT) {
            on_hat++;
            stays = rides_hat(leaves, leaf, &hat);
        } else if (leaf->state == LEAF_FLOATS) {
            stays = ++afloat <= LEAVES_AFLOAT_MAX && float_on(leaves, leaf, sim);
        } else {
            fall(leaves, leaf, sim, (leaves->step + leaf->own) % LOOKS_DOWN_EVERY == 0);
            take_seat(leaf, &hat, &on_hat);
            if (sweep->tip_mps > PARTED_FROM_MPS) {
                part(leaves, i, sweep);
            }
        }
        const Vec2 off = { leaf->at.x - her.x, leaf->at.y - her.y };
        stays &= vec2_dot(off, off) < LEAVES_FLY_M * LEAVES_FLY_M;
        if (stays && leaf->state == LEAF_FALLS && leaf->at.z <= leaf->rests_m) {
            const LeafRest rest = { leaf->rests_m, leaf->rests,
                                    leaf->over_water ? UNDER_WATER : UNDER_GROUND };
            leaf_comes_to_rest(leaves, leaf, &rest);
            stays = leaf->state == LEAF_FLOATS;
        }
        fresh += stays && leaf->is_fresh && leaf->state == LEAF_FALLS;
        if (!stays) {
            leaves->flying[i] = leaves->flying[--leaves->flying_count];
        }
    }
    leaves->fresh_count = fresh;
    leaves->afloat_count = afloat;
    leaves_from_trees(leaves, sim);
}

/* Measures of real ones; how they fall: maple keys and plates of paper of that size, by eye from
 * films. A swing goes like a pendulum on the arc it draws: its time follows from its breadth. */
Leaf leaf_new(LeafKind kind, Vec3 at, int32_t day_of_year, uint32_t own) {
    static const struct {
        float least_m, most_m, rolls, rolls_radps, falls_mps;
        const char *signs;
    } SORT[LEAF_KINDS] = {
        [LEAF_MAPLE] = { 0.045f, 0.075f, 0.35f, 9, 0.95f, "*YXwyvkW" },
        [LEAF_CHERRY] = { 0.055f, 0.080f, 0.45f, 10, 0.95f, "%Q&9e*6x" },
        [LEAF_BAMBOO] = { 0.080f, 0.120f, 0.75f, 13, 1.0f, "l|/l)(!l" },
        [LEAF_PETAL] = { 0.022f, 0.030f, 0.45f, 11, 0.55f, "oc'v,ouc" },
    };
#define ANY(n) hash_unit((n), 0, own)
    const float swing_m = lerpf(0.05f, 0.14f, ANY(0)), tilt = lerpf(0.55f, 0.95f, ANY(1));
    const bool rolls = ANY(2) < SORT[kind].rolls;
    const float way = ANY(3) < 0.5f ? -1.0f : 1.0f;
    Leaf leaf = {
        .at = at,
        .prev = at,
        .heading_rad = TAU_F * ANY(4),
        .turns_radps = lerpf(-1.4f, 1.4f, ANY(5)),
        .phase_rad = TAU_F * ANY(6),
        .rate_radps = way * (rolls ? SORT[kind].rolls_radps * lerpf(0.7f, 1.3f, ANY(7))
                                   : 1.35f * sqrtf(GRAVITY_MPS2 * tanf(tilt) / swing_m) * 0.8f),
        .swing_m = rolls ? 0 : swing_m,
        .tilt_rad = tilt,
        .falls_mps = SORT[kind].falls_mps * lerpf(0.8f, 1.25f, ANY(8)),
        .free = 1,
        .prev_free = 1,
        .rests_m = -INFINITY,
        .rests = { 0, 0, 1 },
        .kind = kind,
        .own = own,
    };
    const float length_m = lerpf(SORT[kind].least_m, SORT[kind].most_m, ANY(9));
    const Vec3 colour = leaf_colour(kind, day_of_year, own, false);
    leaf.mark.normal[3] = (int8_t)(1000 * length_m);
    leaf.mark.look[0] = (uint8_t)(255 * sqrtf(fminf(colour.x, 1)));
    leaf.mark.look[1] = (uint8_t)(255 * sqrtf(fminf(colour.y, 1)));
    leaf.mark.look[2] = (uint8_t)(255 * sqrtf(fminf(colour.z, 1)));
    leaf.mark.look[3] = (uint8_t)(SORT[kind].signs[(int32_t)(8 * ANY(10))] - ' ');
#undef ANY
    return leaf;
}

bool leaf_fly(Leaves *leaves, const Leaf *leaf) {
    if (leaves->flying_count == LEAVES_FLYING_MAX) {
        return false;
    }
    leaves->flying[leaves->flying_count++] = *leaf;
    return true;
}

void leaf_comes_to_rest(Leaves *leaves, Leaf *leaf, const LeafRest *rest) {
    leaf->at.z = leaf->prev.z = rest->height_m;
    leaf->free = leaf->prev_free = 0;
    leaf->vel_mps = (Vec3){ 0, 0, 0 };
    if (rest->kind == UNDER_WATER) {
        leaf->rests = (Vec3){ 0, 0, 1 };
        leaf->state = LEAF_FLOATS;
        leaf->age_s = 0;
        return;
    }
    /* a dry leaf is curled, and lies on others: hardly one lies quite flat */
    const float curl = 0.35f * hash_unit(11, 0, leaf->own);
    const float round_ = TAU_F * hash_unit(12, 0, leaf->own);
    leaf->rests = vec3_norm(
        vec3_add(rest->normal, (Vec3){ curl * cosf(round_), curl * sinf(round_), 0 }));
    int32_t place = leaves->lying_count;
    if (place == LEAVES_LYING_MAX) {
        place = leaves->next_out++ % LEAVES_LYING_MAX;
    } else {
        leaves->lying_count++;
    }
    leaves->lying[place] = mark_at(leaf, 0);
    leaves->lying_kind[place] = (uint8_t)leaf->kind;
    leaves->lying_changes++;
}

void leaves_show(Leaves *leaves, float back_s, float share) {
    leaves->shown_count = 0;
    for (int32_t i = 0; i < leaves->flying_count; i++) {
        if (hash_unit(15, 0, leaves->flying[i].own) <= share) {
            leaves->shown[leaves->shown_count++] = mark_at(&leaves->flying[i], back_s);
        }
    }
}

uint32_t leaves_hash(const Leaves *leaves) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &leaves->made, sizeof leaves->made);
    for (int32_t i = 0; i < leaves->flying_count; i++) {
        const Leaf *leaf = &leaves->flying[i];
        const float state[] = { leaf->at.x,         leaf->at.y,         leaf->at.z,
                                leaf->vel_mps.x,    leaf->vel_mps.y,    leaf->vel_mps.z,
                                leaf->heading_rad,  leaf->phase_rad,    leaf->free };
        hash = fnv1a_bytes(hash, state, sizeof state);
    }
    return fnv1a_bytes(hash, leaves->lying,
                       (size_t)leaves->lying_count * sizeof leaves->lying[0]);
}

static void fall(Leaves *leaves, Leaf *leaf, const Sim *sim, bool looks_down) {
    const float ground_m = terrain_height(&sim->terrain, leaf->at.x, leaf->at.y);
    const Vec3 air = leaf_air_mps(leaves, sim, leaf->at, ground_m);
    Vec3 wants = { air.x, air.y, air.z - leaf->falls_mps };
    if (leaf->swing_m == 0) { /* what rolls glides, a little less far than it falls */
        const float glides = 0.7f * leaf->falls_mps * leaf->free;
        wants.x += glides * cosf(leaf->heading_rad);
        wants.y += glides * sinf(leaf->heading_rad);
    }
    /* so light and broad that it goes with the air at once: in falls_mps / g */
    const float follows = 1 / (1 + SIM_DT_S * GRAVITY_MPS2 / leaf->falls_mps);
    leaf->vel_mps = vec3_lerp(wants, leaf->vel_mps, follows);
    go(leaves, leaf, sim, vec3_scale(leaf->vel_mps, SIM_DT_S));
    leaf->heading_rad += leaf->turns_radps * SIM_DT_S;
    leaf->phase_rad += leaf->rate_radps * SIM_DT_S;
    if (leaf->phase_rad > TAU_F || leaf->phase_rad < 0) {
        leaf->phase_rad -= copysignf(TAU_F, leaf->phase_rad);
    }
    if (looks_down || leaf->rests_m == -INFINITY) {
        const LeafRest rest = leaf_rest_under(leaves->tops, sim, leaf->at, leaf->own);
        leaf->rests_m = rest.height_m;
        leaf->rests = rest.normal;
        leaf->over_water = rest.kind == UNDER_WATER;
    }
    leaf->free = smoothf(0, FREE_M, leaf->at.z - leaf->rests_m);
}

/* past what stands in its way, along it */
static void go(Leaves *leaves, Leaf *leaf, const Sim *sim, Vec3 by) {
    const Vec3 from = leaf->at, to = vec3_add(from, by);
    leaf->at = to;
    if (!leaf_is_wall(leaves->tops, sim, (Vec2){ to.x, to.y }, to.z) ||
        leaf_is_wall(leaves->tops, sim, (Vec2){ from.x, from.y }, from.z)) {
        return;
    }
    if (leaf_is_wall(leaves->tops, sim, (Vec2){ to.x, from.y }, to.z)) {
        leaf->at.x = from.x;
        leaf->vel_mps.x = 0;
    }
    if (leaf_is_wall(leaves->tops, sim, (Vec2){ leaf->at.x, to.y }, to.z)) {
        leaf->at.y = from.y;
        leaf->vel_mps.y = 0;
    }
}

static HatNow hat_now(const Sim *sim) {
    HatNow now = { .is_worn = sim->hero_has_hat };
    if (now.is_worn) {
        const BodyPose pose = body_pose_at(&sim->gait.body, 1);
        const FormFrame skull = { pose.joint[JOINT_HEAD], pose.axes[TURNS_WITH_HEAD], { 0, 0, 0 } };
        now.frame = hero_hat_frame(&skull, &sim->sit, 0);
        now.apex = form_frame_point(&now.frame, (Vec3){ 0, 0, HAT_APEX_M });
        now.her_mps = vec3_len(sim->world.ents[sim->hero_entity].vel);
    }
    return now;
}

/* It lies on straw: it stays until she runs. False never: when it goes, it falls again. */
static bool rides_hat(Leaves *leaves, Leaf *leaf, const HatNow *hat) {
    if (!hat->is_worn || (hat->her_mps > HAT_LOSES_MPS && leaf_chance(leaves) < 0.03f)) {
        leaf->state = LEAF_FALLS;
        leaf->free = 0;
        leaf->rests_m = -INFINITY;
        return true;
    }
    leaf->at = form_frame_point(&hat->frame, leaf->on_hat_m);
    return true;
}

static void take_seat(Leaf *leaf, const HatNow *hat, int32_t *count) {
    if (!hat->is_worn || *count >= ON_HAT_MAX || hat->her_mps > HAT_LOSES_MPS) {
        return;
    }
    const Vec3 up = hat->frame.axes.up, off = vec3_sub(leaf->at, hat->apex);
    const float under_m = -vec3_dot(off, up);
    const Vec3 out = vec3_add(off, vec3_scale(up, under_m));
    const float out_m = vec3_len(out);
    const float into_m = under_m - hero_hat_down_m(fminf(out_m, HAT_RADIUS_M));
    if (out_m > 0.9f * HAT_RADIUS_M || into_m < 0 || into_m > HAT_NEAR_M) {
        return;
    }
    const Vec3 on = vec3_add(leaf->at, vec3_scale(up, into_m + 0.006f));
    const Vec3 from = vec3_sub(on, hat->frame.at);
    const BodyAxes *axes = &hat->frame.axes;
    leaf->on_hat_m =
        vec3_add((Vec3){ vec3_dot(from, axes->fwd), vec3_dot(from, axes->left),
                         vec3_dot(from, up) },
                 hat->frame.stand);
    leaf->rests = vec3_norm(vec3_add(up, vec3_scale(out, 0.6f / fmaxf(out_m, 0.02f))));
    leaf->state = LEAF_ON_HAT;
    leaf->at = on;
    leaf->free = 0;
    (*count)++;
}

/* The wind pushes it over the water, a river takes it along; at the bank it stays. False when it
 * has sunk. */
static bool float_on(Leaves *leaves, Leaf *leaf, const Sim *sim) {
    if (leaf->age_s > FLOATS_S * lerpf(0.6f, 1.4f, hash_unit(13, 0, leaf->own))) {
        return false;
    }
    const Vec2 here = { leaf->at.x, leaf->at.y };
    const Vec2 wind = wind_at_ref(&sim->wind, here.x, here.y);
    Vec3 goes = { SAILS * wind.x, SAILS * wind.y, 0 };
    for (int32_t i = 0; i < leaves->whirl_count; i++) {
        goes = vec3_add(goes, vec3_scale(leaf_whirl_mps(&leaves->whirls[i], leaf->at), 0.25f));
    }
    if (sim->biomes.biome) { /* downhill, as its surface lies */
        const float level_m = biomes_water_level_m(&sim->biomes, &sim->terrain, here);
        const Vec2 east = { here.x + 1, here.y }, north = { here.x, here.y + 1 };
        const Vec2 slope = { level_m - biomes_water_level_m(&sim->biomes, &sim->terrain, east),
                             level_m - biomes_water_level_m(&sim->biomes, &sim->terrain, north) };
        if (vec2_len(slope) > RIVER_SLOPE) {
            const Vec2 down = vec2_norm(slope);
            goes = vec3_add(goes, (Vec3){ RIVER_MPS * down.x, RIVER_MPS * down.y, 0 });
        }
    }
    leaf->vel_mps = vec3_lerp(leaf->vel_mps, (Vec3){ goes.x, goes.y, 0 }, 0.03f);
    const Vec3 to = vec3_add(leaf->at, vec3_scale(leaf->vel_mps, SIM_DT_S));
    const LeafRest rest = leaf_rest_under(leaves->tops, sim, to, leaf->own);
    if (rest.kind == UNDER_WATER) {
        leaf->at = (Vec3){ to.x, to.y, rest.height_m };
        leaf->heading_rad += 0.15f * leaf->turns_radps * SIM_DT_S;
    } else {
        leaf->vel_mps = (Vec3){ 0, 0, 0 };
    }
    return true;
}

/* The edge runs through it: two halves, thrown to both sides of the blade. */
static void part(Leaves *leaves, int32_t nth, const SwordSweep *sweep) {
    Leaf *leaf = &leaves->flying[nth];
    const float before = vec3_dot(vec3_sub(leaf->prev, sweep->prev_base), sweep->edge);
    const float after = vec3_dot(vec3_sub(leaf->at, sweep->base), sweep->edge);
    if (leaf->mark.along[3] != 0 || before <= 0 || after > 0 ||
        leaves->flying_count == LEAVES_FLYING_MAX) {
        return;
    }
    const float when = before / (before - after);
    const Vec3 base = vec3_lerp(sweep->prev_base, sweep->base, when);
    const Vec3 tip = vec3_lerp(sweep->prev_tip, sweep->tip, when);
    const Vec3 blade = vec3_norm(vec3_sub(tip, base)), flat = vec3_cross(blade, sweep->edge);
    const Vec3 off = vec3_sub(vec3_lerp(leaf->prev, leaf->at, when), base);
    const float along_m = vec3_dot(off, blade);
    if (along_m < 0 || along_m > BLADE_M || fabsf(vec3_dot(off, flat)) > BLADE_THICK_M) {
        return;
    }
    leaves->cut++;
    leaf->swing_m = 0; /* half a leaf is lopsided: it rolls */
    leaf->rate_radps = 17;
    leaf->falls_mps *= 1.15f;
    Leaf other = *leaf;
    leaf->mark.along[3] = -LEAF_HALF;
    other.mark.along[3] = LEAF_HALF;
    other.rate_radps = -14;
    other.heading_rad += PI_F;
    other.own = hash_u32(leaf->own);
    leaf->vel_mps = vec3_add(leaf->vel_mps, vec3_scale(flat, 1.6f));
    other.vel_mps = vec3_sub(other.vel_mps, vec3_scale(flat, 1.6f));
    (void)leaf_fly(leaves, &other);
}

/* what moving air takes from the ground */
static void take_up(Leaves *leaves, const Sim *sim) {
    for (int32_t w = 0; w < leaves->whirl_count; w++) {
        const LeafWhirl *whirl = &leaves->whirls[w];
        /* PERF: a gust asks all that lie one step in four; what she stirs is there at once */
        if (!whirl->is_hers && ((leaves->step + (uint32_t)w) % 4 != 0 ||
                                leaves->flying_count > LEAVES_WHIRLED_MAX)) {
            continue;
        }
        const float reach_m = 2 * whirl->wide_m;
        for (int32_t i = leaves->lying_count - 1; i >= 0; i--) {
            const Vec3 at = leaves->lying[i].at;
            const float dx = at.x - whirl->at.x, dy = at.y - whirl->at.y;
            if (dx * dx + dy * dy > reach_m * reach_m) {
                continue;
            }
            const Vec3 mps = leaf_whirl_mps(whirl, at);
            const uint32_t own = hash2_u32(floor_to_i32(at.x * 512), floor_to_i32(at.y * 512), 5);
            const bool is_wet = puddles_wetness_at(&sim->puddles, (Vec2){ at.x, at.y }) > WET_FROM;
            const float holds =
                HOLDS_MPS * (1 + 2.4f * unit_from_u32(own)) * (is_wet ? WET_HOLDS : 1);
            const Vec2 wind = sim->wind.mean_mps;
            if (vec3_len(mps) > holds &&
                (whirl->is_hers || !leaf_is_sheltered(leaves->tops, sim, at, wind))) {
                lift(leaves, i, vec3_scale(mps, 0.7f));
            }
        }
    }
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const int32_t slice = (int32_t)(leaves->step % SLICES);
    for (int32_t i = leaves->lying_count - 1; i >= 0; i--) {
        if (i % SLICES != slice) {
            continue;
        }
        const Vec3 at = leaves->lying[i].at;
        const Vec2 off = { at.x - her.x, at.y - her.y };
        if (vec2_dot(off, off) > LEAVES_REACH_M * LEAVES_REACH_M) {
            drop_lying(leaves, i);
            continue;
        }
        const Vec2 wind = wind_at_ref(&sim->wind, at.x, at.y);
        const float mps = vec2_len(wind), hard = mps / HOP_FROM_MPS;
        const bool goes = leaf_chance(leaves) < HOP_CHANCE * hard * hard * hard;
        if (!goes || mps < HOP_FROM_MPS * (1 + leaf_chance(leaves)) ||
            leaves->flying_count - leaves->fresh_count - leaves->afloat_count > LEAVES_HOP_MAX ||
            puddles_wetness_at(&sim->puddles, (Vec2){ at.x, at.y }) > WET_FROM ||
            leaf_is_sheltered(leaves->tops, sim, at, wind)) {
            continue;
        }
        const float up = lerpf(0.10f, 0.22f, leaf_chance(leaves)) * mps;
        lift(leaves, i, (Vec3){ 0.35f * wind.x, 0.35f * wind.y, up });
    }
}

static void lift(Leaves *leaves, int32_t nth, Vec3 mps) {
    const LeafMark *mark = &leaves->lying[nth];
    Leaf leaf = leaf_new((LeafKind)leaves->lying_kind[nth], mark->at, 0,
                         hash_u32(++leaves->made ^ 0x71f7u));
    leaf.mark = *mark;
    leaf.free = leaf.prev_free = 0;
    leaf.vel_mps = (Vec3){ mps.x, mps.y, fmaxf(mps.z, 0.4f) };
    if (leaf_fly(leaves, &leaf)) {
        drop_lying(leaves, nth);
    }
}

static void drop_lying(Leaves *leaves, int32_t nth) {
    const int32_t last = --leaves->lying_count;
    leaves->lying[nth] = leaves->lying[last];
    leaves->lying_kind[nth] = leaves->lying_kind[last];
    leaves->lying_changes++;
}

/* A swing runs on an arc: at both ends the leaf is highest and stands steepest, its outer edge up;
 * then it slides back down. A roll turns it over and over about a level axis across its way. */
static LeafMark mark_at(const Leaf *leaf, float back_s) {
    const float part_ = 1 - back_s / SIM_DT_S;
    const float free = lerpf(leaf->prev_free, leaf->free, part_);
    const float heading = leaf->heading_rad - leaf->turns_radps * back_s;
    const float phase = leaf->phase_rad - leaf->rate_radps * back_s;
    const Vec2 way = { cosf(heading), sinf(heading) };
    LeafMark mark = leaf->mark;
    mark.at = vec3_lerp(leaf->prev, leaf->at, part_);
    Vec3 normal = leaf->rests;
    float yaw = heading + TAU_F * hash_unit(14, 0, leaf->own);
    if (leaf->state == LEAF_FALLS) {
        const float s = sinf(phase);
        if (leaf->swing_m > 0) {
            const float steep = tanf(leaf->tilt_rad), out_m = leaf->swing_m * s * free;
            mark.at = vec3_add(mark.at, (Vec3){ way.x * out_m, way.y * out_m,
                                                0.5f * steep * s * out_m });
            normal = vec3_norm((Vec3){ -steep * s * way.x, -steep * s * way.y, 1 });
        } else {
            normal = (Vec3){ way.x * s, way.y * s, cosf(phase) };
            yaw = heading + PI_F / 2 + 0.5f * (hash_unit(14, 0, leaf->own) - 0.5f);
        }
        const float side = vec3_dot(normal, leaf->rests) < 0 ? -1.0f : 1.0f;
        normal = vec3_norm(vec3_lerp(vec3_scale(leaf->rests, side), normal, free));
    }
    const Vec3 level = { cosf(yaw), sinf(yaw), 0 };
    const Vec3 along = vec3_norm(vec3_sub(level, vec3_scale(normal, vec3_dot(level, normal))));
    mark.along[0] = (int8_t)(127 * along.x);
    mark.along[1] = (int8_t)(127 * along.y);
    mark.along[2] = (int8_t)(127 * along.z);
    mark.along[3] = (int8_t)(mark.along[3] + (int32_t)(LEAF_FREE * free));
    mark.normal[0] = (int8_t)(127 * normal.x);
    mark.normal[1] = (int8_t)(127 * normal.y);
    mark.normal[2] = (int8_t)(127 * normal.z);
    return mark;
}
