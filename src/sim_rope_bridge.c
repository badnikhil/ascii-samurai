#include "sim_rope_bridge.h"

#include <string.h>

#include "grass_sow.h"
#include "hash.h"
#include "physics_constants.h"
#include "river_flow.h"
#include "sim_splash.h"
#include "village_faces.h"

#define LIVES_WITHIN_M 90.0f /* PERF: farther from her it hangs still */
#define CLEAR_M 3.4f     /* of trees, round the place where one gets on */
#define CLEAR_OUT_M 1.4f /* its middle, from the posts landwards */
#define BARE_M 1.6f      /* and of grass: it is trodden there */
#define WIND_AT_M 8.0f   /* over the water: the deck */

#define POOL_DEEP_M 1.45f
#define POOL_HALF_M 5.0f
#define POOL_FULL_AT_M 0.12f
#define POOL_BELOW_M 1.0f /* down the stream from the middle of the bridge */

/* her feet */
#define WALK_DUTY 0.62f
#define RUN_DUTY 0.36f
#define PUSHES_ASIDE 0.07f /* of what a foot carries: she shifts her weight from side to side */
#define LANDS_S 0.12f
#define LANDS_FROM_MPS 0.8f
#define KEEPS_ASIDE_M 0.34f /* the hand rope holds her: no farther from the middle */

/* TASTE: on planks slippery with rain she shortens her steps */
#define SLICK_PACE 0.62f
#define SLICK_FROM 0.25f
#define SLICK_AT 0.6f

#define REACHES_S 0.35f
#define LETS_GO_S 0.6f
#define HOLDS_ON_S 1.2f
#define SWAYS_HARD_MPS 0.22f
#define BUCKS_HARD_MPS 0.50f
#define TILTS_HARD 0.14f /* the sine across the deck */
#define ARM_MOST_M 0.62f
#define GRIPS_AHEAD_M 0.22f
#define PALM_M (0.5f * HAND_M)
#define PALM_OVER_M 0.035f

#define CATCHES_MPS 4.0f /* she leaps for the water as the deck goes from under her */

#define CEDAR_KG_PER_M3 380.0f
#define PLANK_SPLASH_KG 4.0f /* with its piece of rope */

/* ---- its place ---- */

static void clear_bank(Sim *sim, Vec2 end, Vec2 out) {
    const Vec2 middle = vec2_add(end, vec2_scale(out, CLEAR_OUT_M));
    Trees *trees = &sim->trees;
    for (int32_t i = trees->count - 1; i >= 0; i--) {
        if (vec2_len(vec2_sub(bridge_on_map(trees->items[i].foot), middle)) < CLEAR_M) {
            trees->items[i] = trees->items[--trees->count];
        }
    }
    grass_clear(&sim->grass, (Vec2){ middle.x - BARE_M, middle.y - BARE_M },
                (Vec2){ middle.x + BARE_M, middle.y + BARE_M });
}

void sim_rope_bridge_lay(Sim *sim) {
    RopeBridge *bridge = &sim->bridge;
    sim->bridge_walk = (BridgeWalk){ 0 };
    if (!sim->biomes.biome || !rope_bridge_find(bridge, sim_land(sim), &sim->waterfall)) {
        return;
    }
    rope_bridge_hang(bridge, &sim->terrain, &sim->colliders);
    sim->colliders.deck = bridge;
    const Vec2 near = bridge_on_map(bridge->origin), stream = vec2_add(near, bridge->stream);
    clear_bank(sim, near, vec2_scale(bridge->along, -1));
    clear_bank(sim, vec2_add(near, vec2_scale(bridge->along, bridge->span_m)), bridge->along);
    const Vec2 down = vec2_norm(river_flow_near(&sim->terrain, stream));
    sim->bridge_pool = (RiverPool){ vec2_add(stream, vec2_scale(down, POOL_BELOW_M)), POOL_DEEP_M,
                                    POOL_HALF_M, POOL_FULL_AT_M };
}

/* ---- she on it ---- */

/* What a foot carries: over its stance it grows and fades as half a wave, so that both together
 * carry her weight in the mean of a stride. Standing each has a half. */
static float carried_n(const HeroGait *gait, int32_t side) {
    const float weight_n = HERO_MASS_KG * GRAVITY_MPS2;
    const Foot *foot = &gait->foot[side], *other = &gait->foot[1 - side];
    if (!foot->planted) {
        return 0;
    }
    const float phase = gait->phase + (side == SIDE_LEFT ? 0 : 0.5f);
    const float duty = lerpf(WALK_DUTY, RUN_DUTY, gait->run);
    const float done = clampf((phase - floorf(phase)) / duty, 0, 1);
    const float walks_n = weight_n * PI_F / (4 * duty) * sinf(PI_F * done);
    return lerpf(other->planted ? 0.5f * weight_n : weight_n, walks_n, gait->vigour);
}

static void press_with_feet(Sim *sim) {
    BridgeWalk *walk = &sim->bridge_walk;
    const HeroGait *gait = &sim->gait;
    const Vec2 left = { -sinf(gait->heading_rad), cosf(gait->heading_rad) };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        DeckPlace place;
        const float n = carried_n(gait, side) + 0.5f * walk->lands_n;
        if (n > 0 && rope_bridge_deck_at(&sim->bridge, gait->foot[side].sole, &place)) {
            const Vec2 aside = vec2_scale(left, side_sign(side) * PUSHES_ASIDE * n * gait->vigour);
            rope_bridge_press(&sim->bridge, place, (Vec3){ aside.x, aside.y, -n });
        }
    }
}

static Vec3 moved_by(const RopeBridge *bridge, const Vec3 *was, const DeckPlace *place) {
    return vec3_sub(rope_bridge_deck_point(bridge, *place), *was);
}

static void shift_foot(Foot *foot, Vec3 by) {
    foot->sole = vec3_add(foot->sole, by);
    foot->ankle = vec3_add(foot->ankle, by);
    foot->path = vec3_add(foot->path, by);
}

/* a plank that has come loose falls on by itself */
static void drop_plank(Sim *sim, int32_t station) {
    const RopeBridge *bridge = &sim->bridge;
    const int32_t left = bridge_node(ROPE_FOOT_LEFT, station), right = bridge_node(ROPE_FOOT_RIGHT, station);
    const Vec3 across = vec3_norm(vec3_sub(bridge->pos[left], bridge->pos[right]));
    const Vec3 on = vec3_sub(bridge->pos[left + 1], bridge->pos[left - 1]);
    const Vec3 up = vec3_norm(vec3_cross(on, across)), along = vec3_cross(across, up);
    const Vec3 middle = vec3_add(bridge->origin,
                                 vec3_lerp(bridge->pos[left], bridge->pos[right], 0.5f));
    const Vec3 half_across = vec3_scale(across, BRIDGE_HALF_WIDE_M);
    const Vec3 half_along = vec3_scale(along, 0.5f * BRIDGE_PLANK_WIDE_M);
    const Vec3 top = vec3_add(middle, vec3_scale(up, BRIDGE_DECK_UP_M));
    VillageFace faces[8];
    VillageLook built = { .faces = faces, .room = 8, .at = middle };
    Site3 site = { .look = &built, .seed = hash_u32((uint32_t)station) };
    add_board(&site,
              (Vec3[4]){ vec3_add(vec3_add(top, half_across), half_along),
                         vec3_add(vec3_sub(top, half_across), half_along),
                         vec3_sub(vec3_add(top, half_across), half_along),
                         vec3_sub(vec3_sub(top, half_across), half_along) },
              BRIDGE_PLANK_THICK_M, FACE_BOARDS);
    const Timber cedar = { .share = 1, .kg_per_m3 = CEDAR_KG_PER_M3, .thick_m = BRIDGE_PLANK_THICK_M };
    WoodPiece *plank = wood_drop(&sim->wood, &built, cedar, &sim->colliders);
    plank->vel_mps = vec3_lerp(bridge->vel[left], bridge->vel[right], 0.5f);
    const Vec3 end = vec3_scale(vec3_sub(bridge->vel[left], bridge->vel[right]), 0.25f * plank->mass_kg);
    wood_push(plank, (Vec3){ 0, 0, 0 }, vec3_cross(half_across, end));
}

void sim_rope_bridge_step(Sim *sim) {
    RopeBridge *bridge = &sim->bridge;
    BridgeWalk *walk = &sim->bridge_walk;
    if (!bridge->is_there || sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    walk->came_from = her->pos;
    const Vec2 middle = vec2_add(bridge_on_map(bridge->origin), vec2_scale(bridge->along, 0.5f * bridge->span_m));
    if (vec2_len(vec2_sub(bridge_on_map(her->pos), middle)) > LIVES_WITHIN_M) {
        memcpy(bridge->prev, bridge->pos, sizeof bridge->prev);
        return;
    }
    const Vec2 stream = vec2_add(bridge_on_map(bridge->origin), bridge->stream);
    const BridgeAround around = {
        .terrain = &sim->terrain,
        .wind_mps = vec2_scale(wind_at_ref(&sim->wind, middle.x, middle.y),
                               wind_height_factor(WIND_AT_M, WIND_ROUGHNESS_TALL_GRASS_M)),
        .stream_mps = river_flow_near(&sim->terrain, stream),
    };
    DeckPlace here, feet[SIDE_COUNT];
    bool stands[SIDE_COUNT] = { false, false };
    Vec3 was = { 0, 0, 0 }, foot_was[SIDE_COUNT];
    const bool is_on = her->grounded && rope_bridge_deck_at(bridge, her->pos, &here);
    if (is_on) {
        was = rope_bridge_deck_point(bridge, here);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *foot = &sim->gait.foot[side];
            stands[side] = foot->planted && rope_bridge_deck_at(bridge, foot->sole, &feet[side]);
            foot_was[side] = stands[side] ? rope_bridge_deck_point(bridge, feet[side]) : was;
        }
        press_with_feet(sim);
    }
    walk->lands_n = fmaxf(walk->lands_n - walk->lands_n * SIM_DT_S / LANDS_S, 0);
    const uint32_t said = bridge->said;
    rope_bridge_step(bridge, &around, SIM_DT_S);
    for (uint32_t i = said; i != bridge->said; i++) {
        const BridgeSay *what = &bridge->says[i % BRIDGE_SAYS];
        if (what->what == BRIDGE_SPLASHES) {
            (void)sim_splash(sim, &(Splash){ .at = what->at,
                                             .half_m = vec2_scale(bridge->aside, BRIDGE_HALF_WIDE_M),
                                             .kg = PLANK_SPLASH_KG, .mps = what->hard });
        }
    }
    for (int32_t i = 1; i < BRIDGE_STATIONS - 1; i++) {
        if (bridge->tears[i]) {
            drop_plank(sim, i);
        }
    }
    if (is_on) {
        const Vec3 by = moved_by(bridge, &was, &here);
        her->pos = vec3_add(her->pos, by);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            shift_foot(&sim->gait.foot[side],
                       stands[side] ? moved_by(bridge, &foot_was[side], &feet[side]) : by);
        }
    }
}

/* the way to the water under the bridge that a leap can still take her */
static void leap_for_water(const RopeBridge *bridge, Entity *her) {
    const Vec3 off = vec3_sub(her->pos, bridge->origin);
    const float high_m = fmaxf(off.z - bridge->water_m, 0.5f);
    const float falls_s = sqrtf(2 * high_m / GRAVITY_MPS2);
    const Vec2 way = vec2_scale(vec2_sub(bridge->stream, bridge_on_map(off)), 1 / falls_s);
    const float mps = vec2_len(way);
    const Vec2 leaps = mps > CATCHES_MPS ? vec2_scale(way, CATCHES_MPS / mps) : way;
    her->vel.x = leaps.x;
    her->vel.y = leaps.y;
}

void sim_rope_bridge_hold(Sim *sim) {
    RopeBridge *bridge = &sim->bridge;
    BridgeWalk *walk = &sim->bridge_walk;
    if (!bridge->is_there || sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    her->prev = walk->came_from; /* for the picture: the deck's way counts too */
    DeckPlace here;
    const bool was_on = walk->is_on;
    const float falls_mps = walk->falls_mps;
    walk->is_on = her->grounded && rope_bridge_deck_at(bridge, her->pos, &here);
    walk->falls_mps = her->grounded ? 0 : fmaxf(-her->vel.z, 0);
    if (walk->is_on && falls_mps > LANDS_FROM_MPS) {
        walk->lands_n = HERO_MASS_KG * falls_mps / LANDS_S;
    }
    if (was_on && !her->grounded && her->vel.z <= 0 && !bridge->is_whole) {
        leap_for_water(bridge, her);
    }
    if (!walk->is_on) {
        return;
    }
    /* the hand rope on that side stops her, while it is there */
    const float aside_m = here.side * BRIDGE_HALF_WIDE_M, over_m = fabsf(aside_m) - KEEPS_ASIDE_M;
    const int32_t rail = here.side > 0 ? ROPE_HAND_LEFT : ROPE_HAND_RIGHT;
    if (over_m > 0 && !bridge->parted[rail][here.station]) {
        const Vec2 in = vec2_scale(bridge->aside, here.side > 0 ? -1.0f : 1.0f);
        her->pos.x += in.x * over_m;
        her->pos.y += in.y * over_m;
        const float out_mps = fminf(her->vel.x * in.x + her->vel.y * in.y, 0);
        her->vel.x -= in.x * out_mps;
        her->vel.y -= in.y * out_mps;
    }
}

float sim_rope_bridge_pace(const Sim *sim) {
    const float wet = smoothf(SLICK_FROM, SLICK_AT, sim->wetness.open.soft);
    return sim->bridge_walk.is_on ? lerpf(1, SLICK_PACE, wet) : 1;
}

/* a place on a hand rope beside her, a little ahead; false: nothing of it is there */
static bool find_grip(const Sim *sim, int32_t rope, Vec3 *out) {
    const RopeBridge *bridge = &sim->bridge;
    const float heading = sim->gait.heading_rad;
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    DeckPlace here;
    if (!rope_bridge_deck_at(bridge, (Vec3){ at.x + GRIPS_AHEAD_M * cosf(heading),
                                             at.y + GRIPS_AHEAD_M * sinf(heading), at.z }, &here) ||
        bridge->parted[rope][here.station]) {
        return false;
    }
    const int32_t node = bridge_node(rope, here.station);
    *out = vec3_add(bridge->origin, vec3_lerp(bridge->pos[node], bridge->pos[node + 1], here.on));
    return true;
}

/* the deck throws her about just now */
static bool is_shaken(const Sim *sim) {
    const RopeBridge *bridge = &sim->bridge;
    DeckPlace here;
    if (!sim->bridge_walk.is_on ||
        !rope_bridge_deck_at(bridge, sim->world.ents[sim->hero_entity].pos, &here)) {
        return false;
    }
    const Vec3 mps = rope_bridge_deck_mps(bridge, here);
    const float tilt_m = bridge->pos[bridge_node(ROPE_FOOT_LEFT, here.station)].z -
                         bridge->pos[bridge_node(ROPE_FOOT_RIGHT, here.station)].z;
    return fabsf(vec2_dot(bridge_on_map(mps), bridge->aside)) > SWAYS_HARD_MPS ||
           fabsf(mps.z) > BUCKS_HARD_MPS || fabsf(tilt_m) > TILTS_HARD * 2 * BRIDGE_HALF_WIDE_M;
}

float sim_rope_bridge_reach(Sim *sim) {
    BridgeWalk *walk = &sim->bridge_walk;
    const Vec2 left = { -sinf(sim->gait.heading_rad), cosf(sim->gait.heading_rad) };
    walk->steadies_s = is_shaken(sim) ? HOLDS_ON_S : fmaxf(walk->steadies_s - SIM_DT_S, 0);
    if (walk->reach == 0) { /* with her left hand: her sword arm stays free */
        walk->side = SIDE_LEFT;
        walk->rope = vec2_dot(left, sim->bridge.aside) > 0 ? ROPE_HAND_LEFT : ROPE_HAND_RIGHT;
    }
    Vec3 grip = { 0, 0, 0 };
    Skeleton *body = &sim->gait.body;
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, walk->side)];
    const bool can = walk->is_on && find_grip(sim, walk->rope, &grip) &&
                     vec3_len(vec3_sub(grip, shoulder)) < ARM_MOST_M &&
                     vec2_dot(vec2_sub(bridge_on_map(grip), bridge_on_map(shoulder)), left) > 0;
    const bool wants = can && walk->steadies_s > 0;
    walk->reach = clampf(walk->reach + (wants ? SIM_DT_S / REACHES_S : -SIM_DT_S / LETS_GO_S), 0, 1);
    if (!can || walk->reach == 0) {
        walk->reach = 0;
        return 0;
    }
    const Vec3 fingers = vec3_norm((Vec3){ grip.x - shoulder.x, grip.y - shoulder.y, -0.15f });
    const Vec3 palm = vec3_add(grip, (Vec3){ 0, 0, PALM_OVER_M });
    const float share = smoothf(0, 1, walk->reach);
    skeleton_reach(body, walk->side,
                   &(ArmGoal){ .wrist = vec3_sub(palm, vec3_scale(fingers, PALM_M)),
                               .fingers = fingers,
                               .pole = body_axes_vector(&body->chest, (Vec3){ -0.6f, 0.5f, -0.6f }),
                               .share = share,
                               .palm = { 0, 0, -1 },
                               .shuts = 0.8f });
    return share;
}
