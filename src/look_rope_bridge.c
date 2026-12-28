#include "look_rope_bridge.h"

#include <math.h>

#include "hash.h"

/* half as thick as they are drawn */
#define FOOT_ROPE_M 0.031f
#define HAND_ROPE_M 0.022f
#define TIE_M 0.014f
#define STAY_M 0.026f
#define TURNS_M 0.030f /* the rope wound round a post: so far out from the wood */
#define TURNS_HIGH_M 0.16f

#define PLANK_OUT_M 0.07f /* over its rope, at each end */
#define ROPE_SIGN_M 0.048f
#define TIE_SIGN_M 0.060f
#define GRAIN_LONG_M 0.060f
#define GRAIN_WIDE_M 0.062f

#define POST_UP_M (BRIDGE_SILL_M + BRIDGE_RAIL_M + 0.15f)
#define SILL_M 0.10f /* half as thick as the logs of the sill and the steps */
#define STEP_LONG_M 0.48f
#define STAKE_BEHIND_M 1.7f
#define STAKE_UP_M 0.18f
#define STAKE_M 0.05f
#define ROUND 6

typedef struct {
    VillageLook *look;
    uint32_t seed; /* of the next face: the same in every picture, or its letters would dance */
    Vec2 charred;
} Drawn;

static uint16_t signs_on(float long_m, float sign_m) {
    return (uint16_t)fmaxf(roundf(long_m / sign_m), 1);
}

static void add(Drawn *drawn, const Vec3 corner[4], FaceStuff stuff, uint16_t cols, uint16_t rows) {
    VillageLook *look = drawn->look;
    const uint32_t seed = hash_u32(drawn->seed++);
    if (look->part_count == VILLAGE_PARTS_MAX) {
        return;
    }
    FacePart *part = &look->parts[look->part_count++];
    *part = (FacePart){ .face = { .cols = cols, .rows = rows, .stuff = (uint8_t)stuff,
                                  .glow = stuff == FACE_BOARDS ? UINT8_MAX : 0, .seed = seed },
                        .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } },
                        .charred = drawn->charred };
    for (int32_t i = 0; i < 4; i++) {
        part->face.corner[i] = vec3_sub(corner[i], look->at);
    }
}

/* four sides, no ends: rope goes on into rope */
static void add_rope(Drawn *drawn, Vec3 from, Vec3 to, float half_m, uint16_t signs) {
    const Vec3 along = vec3_norm(vec3_sub(to, from));
    const Vec3 hint = fabsf(along.z) > 0.9f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 side = vec3_scale(vec3_norm(vec3_cross(along, hint)), half_m);
    const Vec3 up = vec3_scale(vec3_norm(vec3_cross(side, along)), half_m);
    const Vec3 ring[5] = { vec3_sub(up, side), vec3_add(up, side), vec3_sub(side, up),
                           vec3_scale(vec3_add(side, up), -1), vec3_sub(up, side) };
    for (int32_t i = 0; i < 4; i++) {
        add(drawn, (Vec3[4]){ vec3_add(from, ring[i]), vec3_add(to, ring[i]),
                              vec3_add(from, ring[i + 1]), vec3_add(to, ring[i + 1]) },
            FACE_ROPE, signs, 1);
    }
}

static void add_plank(Drawn *drawn, const RopeBridge *bridge, int32_t station, float alpha) {
    const int32_t l = bridge_node(ROPE_FOOT_LEFT, station), r = bridge_node(ROPE_FOOT_RIGHT, station);
    const Vec3 left = rope_bridge_node_at(bridge, l, alpha), right = rope_bridge_node_at(bridge, r, alpha);
    const Vec3 on = vec3_add(vec3_sub(rope_bridge_node_at(bridge, l + 1, alpha),
                                      rope_bridge_node_at(bridge, l - 1, alpha)),
                             vec3_sub(rope_bridge_node_at(bridge, r + 1, alpha),
                                      rope_bridge_node_at(bridge, r - 1, alpha)));
    const Vec3 across = vec3_norm(vec3_sub(left, right));
    const Vec3 up = vec3_norm(vec3_cross(on, across));
    const Vec3 along = vec3_scale(vec3_cross(across, up), 0.5f * BRIDGE_PLANK_WIDE_M);
    const Vec3 out = vec3_scale(across, PLANK_OUT_M);
    /* no two were sawn alike */
    const float longer = 0.6f + 0.8f * hash_unit(station, 3, 0xb0a2du);
    const Vec3 top = vec3_scale(up, BRIDGE_DECK_UP_M);
    const Vec3 low = vec3_scale(up, BRIDGE_DECK_UP_M - BRIDGE_PLANK_THICK_M);
    const Vec3 a = vec3_add(left, vec3_scale(out, longer)), b = vec3_sub(right, vec3_scale(out, 2 - longer));
    Vec3 c[2][4]; /* above, below: a and b, ahead and behind */
    for (int32_t k = 0; k < 2; k++) {
        const Vec3 at = k == 0 ? top : low;
        c[k][0] = vec3_add(vec3_add(a, at), along);
        c[k][1] = vec3_add(vec3_add(b, at), along);
        c[k][2] = vec3_sub(vec3_add(a, at), along);
        c[k][3] = vec3_sub(vec3_add(b, at), along);
    }
    const uint16_t cols = signs_on(2 * BRIDGE_HALF_WIDE_M, GRAIN_LONG_M);
    const uint16_t rows = signs_on(BRIDGE_PLANK_WIDE_M, GRAIN_WIDE_M);
    add(drawn, c[0], FACE_BOARDS, cols, rows);
    add(drawn, (Vec3[4]){ c[1][2], c[1][3], c[1][0], c[1][1] }, FACE_BOARDS, cols, rows);
    add(drawn, (Vec3[4]){ c[0][2], c[0][3], c[1][2], c[1][3] }, FACE_BOARDS, cols, 1);
    add(drawn, (Vec3[4]){ c[0][1], c[0][0], c[1][1], c[1][0] }, FACE_BOARDS, cols, 1);
    add(drawn, (Vec3[4]){ c[0][0], c[0][2], c[1][0], c[1][2] }, FACE_BOARDS, rows, 1);
    add(drawn, (Vec3[4]){ c[0][3], c[0][1], c[1][3], c[1][1] }, FACE_BOARDS, rows, 1);
}

/* upright and round */
static void add_post(Drawn *drawn, Vec3 foot, float radius_m, float up_m, FaceStuff stuff) {
    Vec3 ring[ROUND + 1];
    for (int32_t i = 0; i <= ROUND; i++) {
        const float rad = TAU_F * (float)(i % ROUND) / ROUND;
        ring[i] = (Vec3){ foot.x + radius_m * cosf(rad), foot.y + radius_m * sinf(rad), foot.z };
    }
    const Vec3 up = { 0, 0, up_m };
    const bool is_rope = stuff == FACE_ROPE;
    const uint16_t rows = signs_on(up_m, is_rope ? 0.045f : 0.095f);
    for (int32_t i = 0; i < ROUND; i++) {
        add(drawn, (Vec3[4]){ vec3_add(ring[i], up), vec3_add(ring[i + 1], up), ring[i], ring[i + 1] },
            stuff, 2, rows);
    }
    add(drawn, (Vec3[4]){ vec3_add(ring[0], up), vec3_add(ring[1], up), vec3_add(ring[3], up),
                          vec3_add(ring[2], up) }, stuff, 2, 2);
    add(drawn, (Vec3[4]){ vec3_add(ring[0], up), vec3_add(ring[3], up), vec3_add(ring[5], up),
                          vec3_add(ring[4], up) }, stuff, 2, 2);
}

/* a squared log across the way, its upper side at `up_m` */
static void add_log(Drawn *drawn, const RopeBridge *bridge, float at_m, float half_long_m, float up_m) {
    Vec3 end[2][4];
    for (int32_t i = 0; i < 2; i++) {
        const float out_m = i == 0 ? half_long_m : -half_long_m;
        const Vec2 ring[4] = { { -SILL_M, 0 }, { SILL_M, 0 }, { SILL_M, -2 * SILL_M }, { -SILL_M, -2 * SILL_M } };
        for (int32_t k = 0; k < 4; k++) {
            end[i][k] = vec3_add(bridge->origin, rope_bridge_axes(bridge, (Vec3){ at_m + ring[k].x, out_m,
                                                                                  up_m + ring[k].y }));
        }
    }
    const uint16_t cols = signs_on(2 * half_long_m, GRAIN_LONG_M), rows = signs_on(2 * SILL_M, GRAIN_WIDE_M);
    for (int32_t k = 0; k < 4; k++) {
        const int32_t next = (k + 1) % 4;
        add(drawn, (Vec3[4]){ end[0][k], end[1][k], end[0][next], end[1][next] }, FACE_WOOD, cols, rows);
    }
    for (int32_t i = 0; i < 2; i++) {
        add(drawn, (Vec3[4]){ end[i][0], end[i][1], end[i][3], end[i][2] }, FACE_LOGS, rows, rows);
    }
}

/* two posts on a bank, the ropes wound round them, and stays to stakes in the ground behind */
static void add_bank(Drawn *drawn, const RopeBridge *bridge, const Terrain *terrain, bool is_far) {
    const float before = is_far ? 1 : -1;
    const float sill_m = bridge->pos[is_far ? BRIDGE_STATIONS - 1 : 0].z + BRIDGE_DECK_UP_M;
    add_log(drawn, bridge, (is_far ? bridge->span_m : 0) + before * SILL_M, BRIDGE_POST_ASIDE_M - BRIDGE_POST_M,
            sill_m);
    add_log(drawn, bridge, (is_far ? bridge->span_m : 0) + before * 3.2f * SILL_M, STEP_LONG_M,
            0.5f * (sill_m + bridge->bank_m[is_far]));
    const float at_m = is_far ? bridge->span_m + BRIDGE_POST_BACK_M : -BRIDGE_POST_BACK_M;
    const float behind = is_far ? STAKE_BEHIND_M : -STAKE_BEHIND_M;
    for (int32_t side = 0; side < 2; side++) {
        const float out_m = side == 0 ? BRIDGE_POST_ASIDE_M : -BRIDGE_POST_ASIDE_M;
        Vec3 foot = vec3_add(bridge->origin, rope_bridge_axes(bridge, (Vec3){ at_m, out_m, 0 }));
        foot.z = terrain_height(terrain, foot.x, foot.y);
        Vec3 stake = vec3_add(bridge->origin,
                              rope_bridge_axes(bridge, (Vec3){ at_m + behind, 1.25f * out_m, 0 }));
        stake.z = terrain_height(terrain, stake.x, stake.y);
        const Vec3 into = { 0, 0, -0.3f };
        add_post(drawn, vec3_add(foot, into), BRIDGE_POST_M, POST_UP_M + 0.3f, FACE_WOOD);
        add_post(drawn, vec3_add(stake, into), STAKE_M, STAKE_UP_M + 0.3f, FACE_WOOD);
        const Vec3 head = { stake.x, stake.y, stake.z + 0.6f * STAKE_UP_M };
        /* level with the ends of the ropes */
        const float low_m = bridge->origin.z + sill_m - BRIDGE_DECK_UP_M - foot.z;
        const float ups[2] = { low_m, low_m + BRIDGE_RAIL_M };
        for (int32_t i = 0; i < 2; i++) {
            const Vec3 at = { foot.x, foot.y, foot.z + ups[i] };
            add_post(drawn, vec3_sub(at, (Vec3){ 0, 0, 0.5f * TURNS_HIGH_M }), BRIDGE_POST_M + TURNS_M,
                     TURNS_HIGH_M, FACE_ROPE);
            const int32_t node = bridge_node((i == 0 ? ROPE_FOOT_LEFT : ROPE_HAND_LEFT) + side,
                                             is_far ? BRIDGE_STATIONS - 1 : 0);
            add_rope(drawn, at, rope_bridge_node_at(bridge, node, 1), STAY_M,
                     signs_on(vec3_len(rope_bridge_to_post(bridge, is_far, side)), ROPE_SIGN_M));
        }
        const Vec3 top = { foot.x, foot.y, foot.z + ups[1] };
        const uint16_t signs = signs_on(vec3_len(vec3_sub(top, head)), ROPE_SIGN_M);
        add_rope(drawn, head, top, STAY_M, signs);
    }
}

void look_rope_bridge_collect(VillageLook *look, const RopeBridge *bridge, const Terrain *terrain,
                              float alpha) {
    if (!bridge->is_there || !village_look_make_parts(look)) {
        return;
    }
    Drawn drawn = { .look = look, .seed = 0xb21d6e00u };
    add_bank(&drawn, bridge, terrain, false);
    add_bank(&drawn, bridge, terrain, true);
    for (int32_t i = 1; i < BRIDGE_STATIONS - 1; i++) {
        drawn.seed = 0xb21d0000u + 16 * (uint32_t)i;
        if (!bridge->plank_gone[i]) {
            add_plank(&drawn, bridge, i, alpha);
        }
    }
    const float link_m = bridge->span_m / BRIDGE_LINKS;
    for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
        const float half_m = rope < ROPE_HAND_LEFT ? FOOT_ROPE_M : HAND_ROPE_M;
        for (int32_t i = 0; i < BRIDGE_LINKS; i++) {
            const int32_t node = bridge_node(rope, i);
            drawn.seed = 0xb21e0000u + 8 * (uint32_t)node;
            const Vec3 from = rope_bridge_node_at(bridge, node, alpha);
            const Vec3 to = rope_bridge_node_at(bridge, node + 1, alpha);
            const uint16_t signs = signs_on(link_m, ROPE_SIGN_M);
            drawn.charred = (Vec2){ bridge->chars[rope][i], bridge->chars[rope][i] > 0 ? 1e4f : 0 };
            if (!bridge->parted[rope][i]) {
                add_rope(&drawn, from, to, half_m, signs);
                continue;
            }
            /* what is left at each side of the cut goes on along its own rope */
            const uint16_t few = signs_on(0.4f * link_m, ROPE_SIGN_M);
            if (i > 0) {
                const Vec3 on = vec3_sub(from, rope_bridge_node_at(bridge, node - 1, alpha));
                add_rope(&drawn, from, vec3_add(from, vec3_scale(on, 0.4f)), half_m, few);
            }
            if (i + 2 < BRIDGE_STATIONS) {
                const Vec3 back = vec3_sub(to, rope_bridge_node_at(bridge, node + 2, alpha));
                add_rope(&drawn, to, vec3_add(to, vec3_scale(back, 0.4f)), half_m, few);
            }
        }
    }
    drawn.charred = (Vec2){ 0, 0 };
    for (int32_t side = 0; side < 2; side++) {
        for (int32_t i = BRIDGE_TIE_EVERY; i < BRIDGE_STATIONS - 1; i += BRIDGE_TIE_EVERY) {
            const int32_t low = bridge_node(ROPE_FOOT_LEFT + side, i);
            drawn.seed = 0xb21f0000u + 8 * (uint32_t)low;
            if (!bridge->tie_gone[side][i]) {
                add_rope(&drawn, rope_bridge_node_at(bridge, low, alpha),
                         rope_bridge_node_at(bridge, bridge_node(ROPE_HAND_LEFT + side, i), alpha), TIE_M,
                         signs_on(BRIDGE_RAIL_M, TIE_SIGN_M));
            }
        }
    }
}
