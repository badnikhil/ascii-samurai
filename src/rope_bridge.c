#include "rope_bridge.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

/* PERF: many short steps with one pass each hold a chain of 60 links stiffer than few with many */
#define SUBSTEPS 24
#define GROUND_EVERY 4 /* substeps, once a rope has parted */

/* Of old laid rope, from memory: the foot ropes 4 cm thick, the hand ropes 2.4 cm. */
#define FOOT_STIFF_N 6e5f /* force for a stretch of 1: Young's modulus times the section */
#define HAND_STIFF_N 2.2e5f
#define FOOT_BREAKS_N 14000.0f
#define HAND_BREAKS_N 2500.0f /* and its knots */
#define TIE_STIFF_N 5e4f
#define PULL_EASE_S 0.05f

#define PLANKS_TOUCH_M (BRIDGE_PLANK_WIDE_M + 0.01f)
#define HAND_BENDS_M 0.12f /* two neighbours of a hand rope come no nearer: it does not fold up */
#define SWINGS_OUT_PER_S 0.55f /* the ropes rub in their lashings */
#define FALLS_RUB_PER_S 0.08f
#define DRAG_PER_M 0.02f
#define FOOT_WIND_M2 0.032f /* what one station shows the wind: half a plank's edge and its rope */
#define HAND_WIND_M2 0.014f
#define WIND_DRAG 1.2f
/* TASTE: gusts out of the gorge lift the planks by so much of what they press them aside */
#define WIND_LIFTS 0.55f
#define WIND_LIFT_WAVE_M 9.0f
#define WIND_LIFT_HZ 0.40f
#define WOOD_FLOATS 1.6f /* the push of water on cedar over its weight, less that weight */
#define WATER_HOLDS_PER_S 5.0f
#define FLOATS_OVER_M 0.05f

#define DECK_REACH_M 0.5f /* up and down from a foot */
#define DECK_ASIDE 1.15f  /* of BRIDGE_HALF_WIDE_M */
#define STEEPEST 0.9f     /* rise over run, along the deck */
#define TILTS_MOST 0.62f  /* the sine across it: she slides off */

#define RECOIL_NODES 5
#define RECOIL_MPS 4.0f /* strain times the speed of sound along the rope, for a pull of 2.4 kN */
#define RECOIL_AT_N 2400.0f
#define SPILL_STATIONS 5 /* to each side of the cut, their lashings slip off the slack rope */
#define SPILLS 0.75f
#define SPILL_EACH_S 0.09f
#define SPILL_LATE_S 0.45f
#define SHAKEN_LOOSE 0.10f /* of all others */
#define SHAKEN_WITHIN_S 1.6f

#define KNOCKS_FROM_MPS 1.4f
#define TEARS_FROM_MPS 3.2f
#define TEARS_CHANCE 0.15f
#define KNOCK_TABLE_MPS 3.0f
#define GROUND_GRIP 0.5f
#define GIVES_BACK 0.15f

#define CREAKS_BY_N 420.0f
#define CREAK_TABLE_N 900.0f
#define TWANG_TABLE_N 2400.0f

static bool is_foot(int32_t rope) {
    return rope == ROPE_FOOT_LEFT || rope == ROPE_FOOT_RIGHT;
}

static void say(RopeBridge *bridge, BridgeSound what, int32_t node, float hard) {
    bridge->says[bridge->said++ % BRIDGE_SAYS] =
        (BridgeSay){ what, vec3_add(bridge->origin, bridge->pos[node]), hard };
}

/* ---- its parts ---- */

void rope_bridge_tear(RopeBridge *bridge, int32_t station) {
    if (station <= 0 || station >= BRIDGE_STATIONS - 1 || bridge->plank_gone[station]) {
        return;
    }
    bridge->plank_gone[station] = bridge->tears[station] = true;
}

/* The ropes about the cut spring back, and the planks that were lashed there slip off one by one. */
void rope_bridge_part(RopeBridge *bridge, int32_t rope, int32_t link) {
    if (bridge->parted[rope][link]) {
        return;
    }
    bridge->parted[rope][link] = true;
    bridge->is_whole = false;
    const float pull_n = bridge->pulls_n[rope][link];
    const int32_t at = bridge_node(rope, link);
    const Vec3 along = vec3_norm(vec3_sub(bridge->pos[at + 1], bridge->pos[at]));
    for (int32_t i = 0; i < RECOIL_NODES; i++) {
        const float mps = RECOIL_MPS * fminf(pull_n / RECOIL_AT_N, 2) * (1 - (float)i / RECOIL_NODES);
        if (link - i > 0) {
            Vec3 *vel = &bridge->vel[at - i];
            *vel = vec3_sub(*vel, vec3_scale(along, mps));
        }
        if (link + 1 + i < BRIDGE_LINKS) {
            Vec3 *vel = &bridge->vel[at + 1 + i];
            *vel = vec3_add(*vel, vec3_scale(along, mps));
        }
    }
    for (int32_t k = 1; is_foot(rope) && k < BRIDGE_STATIONS - 1; k++) {
        const int32_t off = k <= link ? link - k : k - link - 1;
        const float luck = hash_unit(k, rope, 0x5b1du), late = hash_unit(k, rope, 0x1a7eu);
        const bool is_near = off < SPILL_STATIONS;
        if (bridge->loosens_s[k] == 0 && luck < (is_near ? SPILLS : SHAKEN_LOOSE)) {
            bridge->loosens_s[k] = is_near ? 0.05f + SPILL_EACH_S * (float)off + SPILL_LATE_S * late
                                           : 0.3f + SHAKEN_WITHIN_S * late;
        }
    }
    bool has_parted[2] = { false, false };
    for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
        has_parted[0] = has_parted[0] || bridge->parted[ROPE_FOOT_LEFT][i];
        has_parted[1] = has_parted[1] || bridge->parted[ROPE_FOOT_RIGHT][i];
    }
    bridge->is_down = has_parted[0] && has_parted[1];
    say(bridge, BRIDGE_TWANGS, at, fmaxf(pull_n / TWANG_TABLE_N, 0.3f));
}


/* ---- one short step ---- */

/* Draws two nodes together when they are farther apart than `longest_m`, as an elastic rope does;
 * returns the pull, N. */
static inline float hold(RopeBridge *bridge, int32_t a, int32_t b, float longest_m, float stiff_n,
                         float dt_s) {
    const Vec3 apart = vec3_sub(bridge->pos[b], bridge->pos[a]);
    const float sq = vec3_dot(apart, apart);
    const float light = bridge->lightness[a] + bridge->lightness[b];
    if (sq <= longest_m * longest_m || light == 0) {
        return 0;
    }
    const float m = sqrtf(sq);
    const float gives = longest_m / (stiff_n * dt_s * dt_s);
    const float share = (m - longest_m) / (light + gives);
    const Vec3 pull = vec3_scale(apart, share / m);
    bridge->pos[a] = vec3_add(bridge->pos[a], vec3_scale(pull, bridge->lightness[a]));
    bridge->pos[b] = vec3_sub(bridge->pos[b], vec3_scale(pull, bridge->lightness[b]));
    return share / (dt_s * dt_s);
}

/* what cannot come nearer than that; true when they were */
static inline bool keep_apart(RopeBridge *bridge, int32_t a, int32_t b, float least_m) {
    const Vec3 apart = vec3_sub(bridge->pos[b], bridge->pos[a]);
    const float sq = vec3_dot(apart, apart);
    const float light = bridge->lightness[a] + bridge->lightness[b];
    if (sq >= least_m * least_m || light == 0 || sq < 1e-8f) {
        return false;
    }
    const float m = sqrtf(sq);
    const Vec3 push = vec3_scale(apart, (least_m - m) / (m * light));
    bridge->pos[a] = vec3_sub(bridge->pos[a], vec3_scale(push, bridge->lightness[a]));
    bridge->pos[b] = vec3_add(bridge->pos[b], vec3_scale(push, bridge->lightness[b]));
    return true;
}

static void hold_all(RopeBridge *bridge, float pulls_n[BRIDGE_ROPES][BRIDGE_LINKS], float dt_s) {
    for (int32_t n = 0; n < BRIDGE_LINKS; n++) { /* every other link, then those between: no end goes first */
        const int32_t i = 2 * n < BRIDGE_LINKS ? 2 * n : 2 * n - BRIDGE_LINKS + 1;
        for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
            const int32_t a = bridge_node(rope, i);
            if (!bridge->parted[rope][i]) {
                pulls_n[rope][i] += hold(bridge, a, a + 1, bridge->rest_m[rope][i],
                                         is_foot(rope) ? FOOT_STIFF_N : HAND_STIFF_N, dt_s);
            }
        }
    }
    for (int32_t i = 1; i < BRIDGE_STATIONS - 1; i++) {
        const int32_t left = bridge_node(ROPE_FOOT_LEFT, i), right = bridge_node(ROPE_FOOT_RIGHT, i);
        if (!bridge->plank_gone[i]) { /* a plank is a stiff rod between the foot ropes */
            (void)hold(bridge, left, right, 2 * BRIDGE_HALF_WIDE_M, INFINITY, dt_s);
            (void)keep_apart(bridge, left, right, 2 * BRIDGE_HALF_WIDE_M);
        }
        for (int32_t side = 0; side < 2 && i % BRIDGE_TIE_EVERY == 0; side++) {
            if (!bridge->tie_gone[side][i]) {
                (void)hold(bridge, bridge_node(ROPE_FOOT_LEFT + side, i),
                           bridge_node(ROPE_HAND_LEFT + side, i), bridge->tie_m[side][i],
                           TIE_STIFF_N, dt_s);
            }
        }
    }
    if (bridge->is_whole) { /* then they are taut */
        return;
    }
    for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
        for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
            const int32_t a = bridge_node(rope, i);
            (void)keep_apart(bridge, a, a + 1, is_foot(rope) ? PLANKS_TOUCH_M : HAND_BENDS_M);
        }
    }
}

/* out of the ground, square to it; what comes down hard knocks and may break off */
static void meet_ground(RopeBridge *bridge, const Terrain *terrain, int32_t node, float dt_s) {
    const Vec3 at = vec3_add(bridge->origin, bridge->pos[node]);
    const TerrainSample ground = terrain_sample(terrain, at.x, at.y);
    const float under_m = (float)ground.height_m + BRIDGE_DECK_UP_M - at.z;
    if (under_m <= 0) {
        return;
    }
    const Vec3 out = vec3_norm((Vec3){ -ground.slope_x, -ground.slope_y, 1 });
    bridge->pos[node] = vec3_add(bridge->pos[node], vec3_scale(out, under_m * out.z));
    Vec3 *vel = &bridge->vel[node];
    const float into_mps = -vec3_dot(*vel, out);
    if (into_mps > 0) {
        const Vec3 slides = vec3_add(*vel, vec3_scale(out, into_mps));
        const float slides_mps = vec3_len(slides);
        const float grips = slides_mps > 0 ? fminf(GROUND_GRIP * into_mps / slides_mps, 1) : 0;
        *vel = vec3_add(vec3_scale(slides, 1 - grips), vec3_scale(out, GIVES_BACK * into_mps));
    }
    /* what lies there comes to rest */
    *vel = vec3_scale(*vel, 1 - fminf(3 * dt_s * GROUND_EVERY, 1));
    const int32_t rope = node / BRIDGE_STATIONS, station = node % BRIDGE_STATIONS;
    if (bridge->is_down && is_foot(rope) && into_mps > KNOCKS_FROM_MPS && !bridge->plank_gone[station]) {
        say(bridge, BRIDGE_CLATTERS, node, into_mps / KNOCK_TABLE_MPS);
        if (into_mps > TEARS_FROM_MPS && hash_unit(node, (int32_t)bridge->steps, 7) < TEARS_CHANCE) {
            rope_bridge_tear(bridge, station);
        }
    }
}

static void swim(const RopeBridge *bridge, const BridgeAround *around, int32_t node, Vec3 *vel,
                 float dt_s) {
    const float deep_m = bridge->water_m - bridge->pos[node].z;
    if (deep_m <= 0) {
        return;
    }
    const Vec3 stream = { around->stream_mps.x, around->stream_mps.y, 0 };
    *vel = vec3_lerp(*vel, stream, fminf(WATER_HOLDS_PER_S * dt_s, 1));
    vel->z += GRAVITY_MPS2 * (1 + WOOD_FLOATS) * fminf(deep_m / FLOATS_OVER_M, 1) * dt_s;
}

/* the acceleration of each node that stays the same for a whole step */
static void push_all(const RopeBridge *bridge, const BridgeAround *around, float t_s,
                     Vec3 out[BRIDGE_NODES]) {
    const float half_rho = 0.5f * AIR_DENSITY_KGM3 * WIND_DRAG;
    for (int32_t node = 0; node < BRIDGE_NODES; node++) {
        const Vec3 vel = bridge->vel[node];
        const Vec3 wind = { around->wind_mps.x - vel.x, around->wind_mps.y - vel.y, 0 };
        const bool foot = is_foot(node / BRIDGE_STATIONS);
        const float area = foot ? FOOT_WIND_M2 : HAND_WIND_M2;
        const float mps = vec3_len(wind);
        Vec3 force = vec3_add(bridge->push_n[node], vec3_scale(wind, half_rho * area * mps));
        if (foot) { /* a wave of lift runs along the deck */
            const float at_m = (float)(node % BRIDGE_STATIONS) * bridge->span_m / BRIDGE_LINKS;
            const float wave = sinf(TAU_F * (at_m / WIND_LIFT_WAVE_M - WIND_LIFT_HZ * t_s));
            force.z += WIND_LIFTS * half_rho * area * mps * mps * wave;
        }
        out[node] = vec3_scale(force, bridge->lightness[node]);
        out[node].z -= GRAVITY_MPS2;
    }
}

static void weigh(RopeBridge *bridge);

static void move_all(RopeBridge *bridge, const BridgeAround *around, float rubs, float dt_s) {
    const float sub_s = dt_s / SUBSTEPS;
    float pulls_n[BRIDGE_ROPES][BRIDGE_LINKS] = { { 0 } };
    static Vec3 was[BRIDGE_NODES], gains[BRIDGE_NODES];
    push_all(bridge, around, (float)bridge->steps * dt_s, gains);
    for (int32_t sub = 0; sub < SUBSTEPS; sub++) {
        for (int32_t i = 0; i < BRIDGE_NODES; i++) {
            was[i] = bridge->pos[i];
            if (bridge->lightness[i] == 0) {
                continue;
            }
            Vec3 vel = vec3_add(bridge->vel[i], vec3_scale(gains[i], sub_s));
            if (!bridge->is_whole) {
                swim(bridge, around, i, &vel, sub_s);
            }
            vel = vec3_scale(vel, 1 / (1 + (rubs + DRAG_PER_M * vec3_len(vel)) * sub_s));
            bridge->pos[i] = vec3_add(bridge->pos[i], vec3_scale(vel, sub_s));
        }
        hold_all(bridge, pulls_n, sub_s);
        for (int32_t i = 0; i < BRIDGE_NODES; i++) {
            bridge->vel[i] = vec3_scale(vec3_sub(bridge->pos[i], was[i]), 1 / sub_s);
        }
        for (int32_t i = 0; i < BRIDGE_NODES && !bridge->is_whole && sub % GROUND_EVERY == 0; i++) {
            if (bridge->lightness[i] > 0) {
                meet_ground(bridge, around->terrain, i, sub_s);
            }
        }
    }
    const float eases = 1 - expf(-dt_s / PULL_EASE_S);
    for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
        for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
            bridge->pulls_n[rope][i] =
                lerpf(bridge->pulls_n[rope][i], pulls_n[rope][i] / SUBSTEPS, eases);
        }
    }
}

/* ---- a whole step ---- */

/* the one that is worst off goes first, and takes the pull off the others */
static void break_overloaded(RopeBridge *bridge) {
    int32_t rope = -1, link = 0;
    float worst = 1;
    for (int32_t r = 0; r < BRIDGE_ROPES; r++) {
        for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
            const float holds_n = (is_foot(r) ? FOOT_BREAKS_N : HAND_BREAKS_N) * (1 - bridge->chars[r][i]);
            if (!bridge->parted[r][i] && bridge->pulls_n[r][i] > worst * holds_n) {
                worst = bridge->pulls_n[r][i] / fmaxf(holds_n, 1);
                rope = r;
                link = i;
            }
        }
    }
    if (rope >= 0) {
        rope_bridge_part(bridge, rope, link);
    }
}

static void creak(RopeBridge *bridge) {
    for (int32_t bank = 0; bank < 2; bank++) {
        for (int32_t side = 0; side < 2; side++) {
            const int32_t link = bank == 0 ? 0 : BRIDGE_LINKS - 1;
            const int32_t rope = ROPE_FOOT_LEFT + side;
            const float now_n = bridge->pulls_n[rope][link];
            const float by_n = fabsf(now_n - bridge->heard_n[bank][side]);
            if (by_n > CREAKS_BY_N) {
                bridge->heard_n[bank][side] = now_n;
                say(bridge, BRIDGE_CREAKS, bridge_node(rope, link), by_n / CREAK_TABLE_N);
            }
        }
    }
}

void rope_bridge_step(RopeBridge *bridge, const BridgeAround *around, float dt_s) {
    if (!bridge->is_there) {
        return;
    }
    bridge->step_s = dt_s;
    memcpy(bridge->prev, bridge->pos, sizeof bridge->prev);
    memset(bridge->tears, 0, sizeof bridge->tears);
    move_all(bridge, around, bridge->is_whole ? SWINGS_OUT_PER_S : FALLS_RUB_PER_S, dt_s);
    for (int32_t i = 0; i < BRIDGE_STATIONS; i++) {
        if (bridge->loosens_s[i] > 0 && (bridge->loosens_s[i] -= dt_s) <= 0) {
            rope_bridge_tear(bridge, i);
        }
    }
    break_overloaded(bridge);
    creak(bridge);
    weigh(bridge);
    memset(bridge->push_n, 0, sizeof bridge->push_n);
    bridge->steps++;
}

/* ---- the deck ---- */

static Vec3 middle_of(const RopeBridge *bridge, int32_t station) {
    return vec3_lerp(bridge->pos[bridge_node(ROPE_FOOT_RIGHT, station)],
                     bridge->pos[bridge_node(ROPE_FOOT_LEFT, station)], 0.5f);
}

static bool carries(const RopeBridge *bridge, int32_t station) {
    return station == 0 || station == BRIDGE_STATIONS - 1 || !bridge->plank_gone[station];
}

bool rope_bridge_deck_at(const RopeBridge *bridge, Vec3 at, DeckPlace *out) {
    if (!bridge || !bridge->is_there) {
        return false;
    }
    const Vec3 off = vec3_sub(at, bridge->origin);
    const float along_m = off.x * bridge->along.x + off.y * bridge->along.y;
    const float aside_m = off.x * bridge->aside.x + off.y * bridge->aside.y;
    if (along_m < 0 || along_m > bridge->span_m || fabsf(aside_m) > bridge->span_m / 2 ||
        bridge->is_down) {
        return false;
    }
    for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
        const Vec3 a = middle_of(bridge, i), b = middle_of(bridge, i + 1);
        const float from_m = a.x * bridge->along.x + a.y * bridge->along.y;
        const float to_m = b.x * bridge->along.x + b.y * bridge->along.y;
        if (along_m < from_m || along_m > to_m || to_m - from_m < 1e-4f) {
            continue;
        }
        const DeckPlace place = { i, (along_m - from_m) / (to_m - from_m), 0 };
        const Vec3 left = vec3_lerp(bridge->pos[bridge_node(ROPE_FOOT_LEFT, i)],
                                    bridge->pos[bridge_node(ROPE_FOOT_LEFT, i + 1)], place.on);
        const Vec3 right = vec3_lerp(bridge->pos[bridge_node(ROPE_FOOT_RIGHT, i)],
                                     bridge->pos[bridge_node(ROPE_FOOT_RIGHT, i + 1)], place.on);
        const float left_m = left.x * bridge->aside.x + left.y * bridge->aside.y;
        const float right_m = right.x * bridge->aside.x + right.y * bridge->aside.y;
        const float broad_m = left_m - right_m;
        if (broad_m < BRIDGE_HALF_WIDE_M || fabsf(b.z - a.z) > STEEPEST * (to_m - from_m) ||
            fabsf(left.z - right.z) > TILTS_MOST * 2 * BRIDGE_HALF_WIDE_M ||
            !(carries(bridge, i) || carries(bridge, i + 1))) {
            return false;
        }
        const float side = 2 * (aside_m - right_m) / broad_m - 1;
        const float deck_m = lerpf(right.z, left.z, 0.5f * (side + 1)) + BRIDGE_DECK_UP_M;
        *out = (DeckPlace){ i, place.on, side };
        return fabsf(side) < DECK_ASIDE && fabsf(off.z - deck_m) < DECK_REACH_M;
    }
    return false;
}

static Vec3 of_nodes(const Vec3 *nodes, DeckPlace place) {
    const Vec3 left = vec3_lerp(nodes[bridge_node(ROPE_FOOT_LEFT, place.station)],
                                nodes[bridge_node(ROPE_FOOT_LEFT, place.station + 1)], place.on);
    const Vec3 right = vec3_lerp(nodes[bridge_node(ROPE_FOOT_RIGHT, place.station)],
                                 nodes[bridge_node(ROPE_FOOT_RIGHT, place.station + 1)], place.on);
    return vec3_lerp(right, left, 0.5f * (place.side + 1));
}

Vec3 rope_bridge_deck_point(const RopeBridge *bridge, DeckPlace place) {
    const Vec3 up = { 0, 0, BRIDGE_DECK_UP_M };
    return vec3_add(bridge->origin, vec3_add(of_nodes(bridge->pos, place), up));
}

Vec3 rope_bridge_deck_mps(const RopeBridge *bridge, DeckPlace place) {
    const Vec3 by = vec3_sub(of_nodes(bridge->pos, place), of_nodes(bridge->prev, place));
    return vec3_scale(by, 1 / bridge->step_s);
}

/* over the two steps before a sill her way rises evenly */
static float steps_m(const RopeBridge *bridge, Vec3 at) {
    const Vec3 off = vec3_sub(at, bridge->origin);
    const float along_m = off.x * bridge->along.x + off.y * bridge->along.y;
    const float aside_m = off.x * bridge->aside.x + off.y * bridge->aside.y;
    const bool is_far = along_m > 0.5f * bridge->span_m;
    const float before_m = is_far ? along_m - bridge->span_m : -along_m;
    if (before_m < 0 || before_m > BRIDGE_STEPS_M || fabsf(aside_m) > BRIDGE_HALF_WIDE_M) {
        return -INFINITY;
    }
    const int32_t sill = bridge_node(ROPE_FOOT_LEFT, is_far ? BRIDGE_STATIONS - 1 : 0);
    return bridge->origin.z + lerpf(bridge->pos[sill].z + BRIDGE_DECK_UP_M, bridge->bank_m[is_far],
                                    before_m / BRIDGE_STEPS_M);
}

float rope_bridge_floor_m(const RopeBridge *bridge, Vec3 at) {
    DeckPlace place;
    if (!bridge || !bridge->is_there) {
        return -INFINITY;
    }
    return rope_bridge_deck_at(bridge, at, &place) ? rope_bridge_deck_point(bridge, place).z
                                                   : steps_m(bridge, at);
}

void rope_bridge_press(RopeBridge *bridge, DeckPlace place, Vec3 force_n) {
    const float left = clampf(0.5f * (place.side + 1), 0, 1);
    for (int32_t i = 0; i < 2; i++) {
        const float on = i ? place.on : 1 - place.on;
        for (int32_t side = 0; side < 2; side++) {
            Vec3 *push = &bridge->push_n[bridge_node(ROPE_FOOT_LEFT + side, place.station + i)];
            *push = vec3_add(*push, vec3_scale(force_n, on * (side == 0 ? left : 1 - left)));
        }
    }
}

uint32_t rope_bridge_hash(uint32_t hash, const RopeBridge *bridge) {
    if (!bridge->is_there) {
        return hash;
    }
    hash = fnv1a_bytes(hash, bridge->pos, sizeof bridge->pos);
    hash = fnv1a_bytes(hash, bridge->vel, sizeof bridge->vel);
    hash = fnv1a_bytes(hash, bridge->chars, sizeof bridge->chars);
    hash = fnv1a_bytes(hash, bridge->parted, sizeof bridge->parted);
    return fnv1a_bytes(hash, bridge->plank_gone, sizeof bridge->plank_gone);
}

/* ---- how it is hung ---- */

#define PLANK_KG_PER_M3 380.0f /* cedar */
#define FOOT_ROPE_KG_PER_M 1.0f
#define HAND_ROPE_KG_PER_M 0.4f
#define TIE_KG 0.12f
#define SAGS 0.055f /* of the span, before anything pulls */
#define HAND_TAUT 0.985f
#define SETTLES_STEPS 420
#define SETTLES_PER_S 2.5f
#define POST_HIGH_M (BRIDGE_SILL_M + BRIDGE_RAIL_M + 0.15f)
#define SETTLE_DT_S (1.0f / 60)

static void weigh(RopeBridge *bridge) {
    const float link_m = bridge->span_m / BRIDGE_LINKS;
    const float plank_kg = 2 * BRIDGE_HALF_WIDE_M * BRIDGE_PLANK_WIDE_M * BRIDGE_PLANK_THICK_M * PLANK_KG_PER_M3;
    for (int32_t i = 0; i < BRIDGE_STATIONS; i++) {
        const bool is_fast = i == 0 || i == BRIDGE_STATIONS - 1;
        const float plank = bridge->plank_gone[i] ? 0 : 0.5f * plank_kg;
        const float tie = i % BRIDGE_TIE_EVERY == 0 ? 0.5f * TIE_KG : 0;
        for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
            const float kg = is_foot(rope) ? FOOT_ROPE_KG_PER_M * link_m + plank + tie
                                           : HAND_ROPE_KG_PER_M * link_m + tie;
            bridge->lightness[bridge_node(rope, i)] = is_fast ? 0 : 1 / kg;
        }
    }
}

static void measure(RopeBridge *bridge) {
    for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
        for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
            const int32_t a = bridge_node(rope, i);
            bridge->rest_m[rope][i] = vec3_len(vec3_sub(bridge->pos[a + 1], bridge->pos[a]));
        }
    }
    for (int32_t i = 0; i < BRIDGE_STATIONS; i++) {
        for (int32_t side = 0; side < 2; side++) {
            bridge->tie_m[side][i] =
                HAND_TAUT * vec3_len(vec3_sub(bridge->pos[bridge_node(ROPE_HAND_LEFT + side, i)],
                                              bridge->pos[bridge_node(ROPE_FOOT_LEFT + side, i)]));
        }
    }
}

Vec3 rope_bridge_to_post(const RopeBridge *bridge, int32_t bank, int32_t side) {
    const float out_m = BRIDGE_POST_ASIDE_M - BRIDGE_HALF_WIDE_M;
    return rope_bridge_axes(bridge, (Vec3){ bank == 0 ? -BRIDGE_POST_BACK_M : BRIDGE_POST_BACK_M,
                                            side == 0 ? out_m : -out_m, 0 });
}

void rope_bridge_hang(RopeBridge *bridge, const Terrain *terrain, Colliders *colliders) {
    const Vec2 far = { bridge->origin.x + bridge->span_m * bridge->along.x,
                       bridge->origin.y + bridge->span_m * bridge->along.y };
    const float rises_m = terrain_height(terrain, far.x, far.y) - bridge->origin.z;
    bridge->is_there = bridge->is_whole = true;
    bridge->step_s = SETTLE_DT_S;
    for (int32_t i = 0; i < BRIDGE_STATIONS; i++) {
        const float on = (float)i / BRIDGE_LINKS;
        const float z = rises_m * on - 4 * SAGS * bridge->span_m * on * (1 - on) +
                        BRIDGE_SILL_M - BRIDGE_DECK_UP_M;
        for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
            const float side = rope == ROPE_FOOT_LEFT || rope == ROPE_HAND_LEFT ? 1 : -1;
            bridge->pos[bridge_node(rope, i)] = rope_bridge_axes(
                bridge, (Vec3){ on * bridge->span_m, side * BRIDGE_HALF_WIDE_M,
                                z + (is_foot(rope) ? 0 : BRIDGE_RAIL_M) });
        }
    }
    weigh(bridge);
    measure(bridge);
    const BridgeAround calm = { .terrain = terrain };
    for (int32_t i = 0; i < SETTLES_STEPS; i++) {
        move_all(bridge, &calm, SETTLES_PER_S, SETTLE_DT_S);
    }
    memset(bridge->vel, 0, sizeof bridge->vel);
    memcpy(bridge->prev, bridge->pos, sizeof bridge->prev);
    for (int32_t bank = 0; bank < 2; bank++) {
        const Vec3 foot = vec3_add(
            bridge->origin,
            rope_bridge_axes(bridge, (Vec3){ bank == 0 ? -BRIDGE_STEPS_M : bridge->span_m + BRIDGE_STEPS_M, 0, 0 }));
        bridge->bank_m[bank] = terrain_height(terrain, foot.x, foot.y) - bridge->origin.z;
        for (int32_t side = 0; side < 2; side++) {
            const int32_t rope = ROPE_FOOT_LEFT + side;
            bridge->heard_n[bank][side] = bridge->pulls_n[rope][bank == 0 ? 0 : BRIDGE_LINKS - 1];
            const int32_t end = bridge_node(rope, bank == 0 ? 0 : BRIDGE_STATIONS - 1);
            const Vec3 at = vec3_add(rope_bridge_node_at(bridge, end, 1), rope_bridge_to_post(bridge, bank, side));
            const Shape post = shape_post((Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) - 0.3f },
                                          BRIDGE_POST_M, POST_HIGH_M + 0.3f);
            (void)colliders_add(colliders, &post, &SURFACE_WOOD);
        }
    }
}
