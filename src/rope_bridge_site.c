/* Where the bridge hangs: over the gorge that the waterfall has cut, where both banks stand high
 * and equally high; and how it is hung there. It only reads the land. */
#include <math.h>
#include <string.h>

#include "rope_bridge.h"

#define FROM_FALL_M 15.0f /* along the stream: behind the pool, */
#define TO_FALL_M 45.0f
#define TURNS 12 /* directions that are tried over each place */
#define SPAN_LEAST_M 10.0f
#define SPAN_MOST_M 22.0f
#define OFF_MIDDLE_M 13.0f
#define LOOKS_EVERY_M 0.25f
#define HIGH_LEAST_M 3.0f /* over the water */
#define SAG_CLEARS 0.085f /* of the span: so low it hangs under somebody, and the bank has to be lower */
#define BANK_M 4.0f       /* so far behind the posts the ground is looked at */
#define BANK_STEEPEST 0.45f
#define UNEVEN_COSTS 2.0f  /* the same, for each metre that one bank is higher than the other */
#define FACE_M 2.0f       /* so far out from the posts one sees how steep the rock is */
#define STEEP_COSTS_M 6.0f /* of height, for a bank that rises by a metre a metre */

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

static float height_at(const Terrain *t, Vec2 middle, Vec2 along, float off_m) {
    return terrain_height(t, middle.x + off_m * along.x, middle.y + off_m * along.y);
}

/* how far from the middle the ground comes up to that height, or OFF_MIDDLE_M */
static float comes_up_m(const Terrain *t, Vec2 middle, Vec2 along, float to_m) {
    float off_m = 1;
    while (off_m < OFF_MIDDLE_M && height_at(t, middle, along, off_m) < to_m) {
        off_m += LOOKS_EVERY_M;
    }
    return off_m;
}

/* the ropes would drag on the slope */
static bool lies_on_ground(const Terrain *t, Vec2 middle, Vec2 along, float from_m, float to_m, float high_m) {
    const float span_m = to_m - from_m;
    for (float off_m = from_m + 1; off_m < to_m - 1; off_m += 1) {
        const float on = (off_m - from_m) / span_m;
        if (height_at(t, middle, along, off_m) > high_m - 4 * SAG_CLEARS * span_m * on * (1 - on)) {
            return true;
        }
    }
    return false;
}

/* off: from the stream to its first bank, the one that falls away more steeply */
static void begin_at(RopeBridge *bridge, const Terrain *t, const FallLinePoint *point, Vec2 off,
                     float span_m) {
    const Vec2 at = vec2_add(point->at, off);
    bridge->origin = (Vec3){ at.x, at.y, terrain_height(t, at.x, at.y) };
    bridge->along = vec2_norm(vec2_scale(off, -1));
    bridge->aside = (Vec2){ -bridge->along.y, bridge->along.x };
    bridge->span_m = span_m;
    bridge->water_m = point->level_m - bridge->origin.z;
    bridge->stream = vec2_scale(off, -1);
}

bool rope_bridge_find(RopeBridge *bridge, MappedLand land, const Waterfall *fall) {
    const Terrain *terrain = land.terrain;
    *bridge = (RopeBridge){ 0 };
    float best = 0;
    for (int32_t p = 0; fall->is_there && p < fall->line_count; p++) {
        const FallLinePoint *point = &fall->line[p];
        /* things fall and float in the water of the map: right behind the fall there is none of it */
        const bool has_water = biomes_water_level_m(land.biomes, terrain, point->at) >
                               terrain_height(terrain, point->at.x, point->at.y);
        if (point->along_m < FROM_FALL_M || point->along_m > TO_FALL_M || !has_water) {
            continue;
        }
        for (int32_t turn = 0; turn < TURNS; turn++) {
            const float rad = PI_F * (float)turn / TURNS;
            const Vec2 along = { cosf(rad), sinf(rad) }, back = { -along.x, -along.y };
            for (float high_m = point->level_m + HIGH_LEAST_M; high_m < fall->lip.z + 4; high_m += 0.2f) {
                const float to_m = comes_up_m(terrain, point->at, along, high_m);
                const float from_m = -comes_up_m(terrain, point->at, back, high_m);
                const float span_m = to_m - from_m;
                if (span_m > SPAN_MOST_M) {
                    break;
                }
                const float near = fabsf(height_at(terrain, point->at, along, from_m - BANK_M) - high_m);
                const float far = fabsf(height_at(terrain, point->at, along, to_m + BANK_M) - high_m);
                const float steep = fmaxf(near, far) / BANK_M;
                const float uneven_m = fabsf(height_at(terrain, point->at, along, from_m) -
                                             height_at(terrain, point->at, along, to_m));
                const float score = high_m - point->level_m - STEEP_COSTS_M * steep - UNEVEN_COSTS * uneven_m;
                if (score <= best || span_m < SPAN_LEAST_M || steep > BANK_STEEPEST ||
                    lies_on_ground(terrain, point->at, along, from_m, to_m, high_m)) {
                    continue;
                }
                best = score;
                const bool is_steeper = height_at(terrain, point->at, along, from_m + FACE_M) <
                                        height_at(terrain, point->at, along, to_m - FACE_M);
                begin_at(bridge, terrain, point, is_steeper ? vec2_scale(along, from_m)
                                                            : vec2_scale(along, to_m), span_m);
            }
        }
    }
    return best > 0;
}

/* ---- how it is hung ---- */


void rope_bridge_weigh(RopeBridge *bridge) {
    const float link_m = bridge->span_m / BRIDGE_LINKS;
    const float plank_kg = 2 * BRIDGE_HALF_WIDE_M * BRIDGE_PLANK_WIDE_M * BRIDGE_PLANK_THICK_M * PLANK_KG_PER_M3;
    for (int32_t i = 0; i < BRIDGE_STATIONS; i++) {
        const bool is_fast = i == 0 || i == BRIDGE_STATIONS - 1;
        const float plank = bridge->plank_gone[i] ? 0 : 0.5f * plank_kg;
        const float tie = i % BRIDGE_TIE_EVERY == 0 ? 0.5f * TIE_KG : 0;
        for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
            const float kg = rope_is_foot(rope) ? FOOT_ROPE_KG_PER_M * link_m + plank + tie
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
                                z + (rope_is_foot(rope) ? 0 : BRIDGE_RAIL_M) });
        }
    }
    rope_bridge_weigh(bridge);
    measure(bridge);
    const BridgeAround calm = { .terrain = terrain };
    for (int32_t i = 0; i < SETTLES_STEPS; i++) {
        rope_bridge_move(bridge, &calm, SETTLES_PER_S, SETTLE_DT_S);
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
