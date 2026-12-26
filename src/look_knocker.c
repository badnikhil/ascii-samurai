#include "look_knocker.h"

#include "garden_stones.h"
#include "hash.h"
#include "look_scene.h"
#include "physics_constants.h"
#include "set_build.h"

#define ROUND 12
#define SLANT_M 0.06f /* half of the way that its mouth is cut back */
#define HOLLOW 0.74f  /* of its breadth */
#define KNEE_M 0.26f  /* from joint to joint */
#define JOINTS 4
#define POST_ASIDE_M 0.095f
#define POST_M 0.055f
#define SPOUT_M 0.036f
#define SPOUT_LONG_M 0.80f
#define SPOUT_FALLS 0.10f
#define SPOUT_OUT_M 0.335f /* along the way from the axle to where the water leaves it */
#define STREAM_MPS 0.32f   /* and so fast */
#define STREAM_SIGNS_PER_S 20.0f
#define STREAM_THIN_M 0.024f /* half a sign, for 0.1 kg/s */
#define DROP_WIDE_M 0.030f   /* the same, for a drop of 30 g */
#define DROP_WIDEST_M 0.036f
#define DROP_FULL_KG 0.030f
#define SPRAY_WIDE_M 0.016f

static const SetWeave SKIN = { "|!|:|I'|", SET_BAMBOO, { 0.040f, 0.070f }, 2.6f, 0.45f };
static const SetWeave POST = { "|H|", SET_WOOD, { 0.036f, 0.075f }, 1.5f, 0.2f };
static const SetWeave AXLE = { "=", SET_WOOD, { 0.050f, 0.055f }, 1.6f, 0.1f };

#define BODY SET_LEAF /* the green that mesh.glsl lights as a closed form */

typedef struct { /* a straight culm: from its open end to the other, and up at right angles */
    Vec3 mouth, along, up;
    float long_m, radius_m, slant_m;
} Culm;

static void add_culm(LookSet *set, const Culm *culm);
static void add_skin_signs(LookSet *set, const Vec3 *points);
static void add_joint(LookSet *set, const Culm *culm, float at_m);
static void add_water_sign(LookSet *set, Vec3 at, Vec3 down, Vec2 half_m, char glyph, float tone);
static void add_stream(LookSet *set, const WaterKnocker *k, Vec3 axle, float time_s);
static void add_drops(LookSet *set, const WaterKnocker *k, Vec3 origin, float alpha);

#define SPOUT_ASIDE_M 0.034f /* so much the water goes aside while it falls */

/* where the water leaves the spout, from under the axle */
static Vec3 spout_end(Vec2 way) {
    return (Vec3){ way.x * SPOUT_OUT_M - way.y * SPOUT_ASIDE_M,
                   way.y * SPOUT_OUT_M + way.x * SPOUT_ASIDE_M, KNOCKER_SPOUT_UP_M };
}

/* the way of the spout, from its source to there */
static Vec3 spout_way(Vec2 way) {
    return vec3_norm(
        (Vec3){ 0.85f * way.x + 0.53f * way.y, 0.85f * way.y - 0.53f * way.x, -SPOUT_FALLS });
}

void look_knocker_build(LookSet *set, Vec3 foot, Vec2 way) {
    const Vec2 beside = { -way.y, way.x };
    for (int32_t i = -1; i <= 1; i += 2) {
        const Vec2 at = { foot.x + (float)i * POST_ASIDE_M * beside.x,
                          foot.y + (float)i * POST_ASIDE_M * beside.y };
        const float half = 0.5f * POST_M;
        set_box(set, (Vec3){ at.x - half, at.y - half, foot.z },
                (Vec3){ at.x + half, at.y + half, foot.z + KNOCKER_AXLE_UP_M + 0.11f }, &POST,
                &POST);
    }
    /* the axle comes out of the posts on both sides */
    const Vec3 pin = { foot.x, foot.y, foot.z + KNOCKER_AXLE_UP_M };
    const Vec3 along = { beside.x, beside.y, 0 }, up = { 0, 0, 1 };
    const float half_m = POST_ASIDE_M + 0.07f;
    const SetFace face = { vec3_add(vec3_sub(pin, vec3_scale(along, half_m)),
                                    (Vec3){ 0, 0, 0.02f }),
                           along, vec3_cross(vec3_cross(up, along), along) };
    set_cover(set, &face, (Vec2){ 2 * half_m, 0.04f }, &AXLE);
    /* the stone lies so high that the tail comes down on it */
    const float back_m = KNOCKER_TAIL_M * cosf(KNOCKER_REST_RAD) - 0.03f;
    const float top_m = KNOCKER_AXLE_UP_M - KNOCKER_TAIL_M * sinf(KNOCKER_REST_RAD) -
                        KNOCKER_RADIUS_M * cosf(KNOCKER_REST_RAD);
    garden_flat_stone(set, (Vec3){ foot.x - way.x * back_m, foot.y - way.y * back_m, foot.z },
                      (Vec3){ 0.20f, 0.17f, top_m }, 981);
    const Vec3 runs = spout_way(way);
    const Vec3 end = vec3_add(foot, spout_end(way));
    const Vec3 back = vec3_scale(runs, -1);
    const Vec3 side = vec3_norm(vec3_cross(up, back));
    add_culm(set, &(Culm){ end, back, vec3_cross(back, side), SPOUT_LONG_M, SPOUT_M, 0.02f });
    const Vec3 source = vec3_add(end, vec3_scale(back, SPOUT_LONG_M - 0.10f));
    add_culm(set, &(Culm){ { source.x, source.y, source.z + 0.10f },
                           { 0, 0, -1 },
                           { 1, 0, 0 },
                           source.z + 0.10f - foot.z,
                           0.050f,
                           0 });
}

void look_knocker_collect(LookScene *look, const WaterKnocker *knocker, float alpha) {
    if (!knocker->is_there) {
        return;
    }
    LookSet set = { .mesh = look->things,
                    .at = vec3_scale(look->camera.fwd, -1) }; /* the kit builds into sets */
    WaterKnocker here = *knocker;
    here.axle = vec3_sub(knocker->axle, look->origin);
    const float turn_rad = lerpf(knocker->prev_rad, knocker->turn_rad, alpha);
    const Vec3 mouth = knocker_place(&here, turn_rad, KNOCKER_LIP_M, 0);
    const Vec3 tail = knocker_place(&here, turn_rad, -KNOCKER_TAIL_M, 0);
    const Vec3 up = vec3_sub(knocker_place(&here, turn_rad, 0, 1), here.axle);
    add_culm(&set, &(Culm){ mouth, vec3_norm(vec3_sub(tail, mouth)), up,
                            KNOCKER_LIP_M + KNOCKER_TAIL_M, KNOCKER_RADIUS_M, SLANT_M });
    add_stream(&set, &here, here.axle, look->time_s);
    add_drops(&set, knocker, look->origin, alpha);
    look->things = set.mesh;
}

/* a closed skin with its signs along the grain, a paler ring at every joint, and a dark hollow */
static void add_culm(LookSet *set, const Culm *culm) {
    const Vec3 ahead = vec3_cross(culm->up, culm->along);
    const Vec3 near = vec3_add(culm->mouth, vec3_scale(culm->along, culm->slant_m));
    const Vec3 far = vec3_add(culm->mouth, vec3_scale(culm->along, culm->long_m));
    const float r = culm->radius_m;
    const Vec3 right = vec3_scale(culm->up, r), cut = vec3_scale(culm->along, culm->slant_m);
    const Vec3 rim = vec3_add(right, cut), out = vec3_scale(ahead, r);
    const MeshRing skin[2] = { { near, rim, out }, { far, right, out } };
    const MeshRing lid[2] = { { far, right, out },
                              { far, vec3_scale(right, 0.01f), vec3_scale(out, 0.01f) } };
    const MeshRing hollow[2] = { { near, vec3_scale(rim, 0.01f), vec3_scale(out, 0.01f) },
                                 { near, vec3_scale(rim, HOLLOW), vec3_scale(out, HOLLOW) } };
    const MeshRing edge[2] = { hollow[1], skin[0] };
    Vec3 points[2 * ROUND];
    mesh_net_round(skin, 2, ROUND, points);
    mesh_add_net(&set->mesh, &(MeshNet){ points, ROUND, 2, true, BODY, MESH_KEPT });
    add_skin_signs(set, points);
    const struct {
        const MeshRing *rings;
        uint8_t stuff;
    } ENDS[] = { { lid, BODY }, { hollow, SET_BEAM }, { edge, BODY } };
    for (int32_t i = 0; i < 3; i++) {
        mesh_net_round(ENDS[i].rings, 2, ROUND, points);
        mesh_add_net(&set->mesh, &(MeshNet){ points, ROUND, 2, true, ENDS[i].stuff, MESH_KEPT });
    }
    for (float at_m = culm->long_m - 0.03f; at_m > 2 * culm->slant_m + 0.04f; at_m -= KNEE_M) {
        add_joint(set, culm, at_m);
    }
}

/* set_net without its body */
static void add_skin_signs(LookSet *set, const Vec3 *points) {
    const int32_t vertices = set->mesh.vertex_count, indices = set->mesh.index_count;
    set_net(set, points, ROUND, 2, true, &SKIN);
    set->mesh.vertex_count = vertices;
    set->mesh.index_count = indices;
}

/* the signs stand round it, each across the grain */
static void add_joint(LookSet *set, const Culm *culm, float at_m) {
    enum { SIGNS = 8 };
    const Vec3 ahead = vec3_cross(culm->up, culm->along);
    const Vec3 middle = vec3_add(culm->mouth, vec3_scale(culm->along, at_m));
    for (int32_t i = 0; i < SIGNS; i++) {
        const float turn = TAU_F * (float)i / SIGNS, c = cosf(turn), s = sinf(turn);
        const Vec3 out = vec3_add(vec3_scale(culm->up, c), vec3_scale(ahead, s));
        const Vec3 round = vec3_add(vec3_scale(culm->up, -s), vec3_scale(ahead, c));
        const SetFace face = { vec3_add(middle, vec3_scale(out, culm->radius_m + 0.003f)), round,
                               culm->along };
        set_sign(set, &face,
                 &(SetSign){ { 0, 0 },
                             { TAU_F * culm->radius_m / SIGNS * 1.25f, 0.075f },
                             SET_BAMBOO,
                             '=',
                             3.2f });
    }
}

/* it turns to the eye, its height along `down` as the eye sees that */
static void add_water_sign(LookSet *set, Vec3 at, Vec3 down, Vec2 half_m, char glyph, float tone) {
    const Vec3 to_eye = set->at; /* where a set stands says nothing here */
    const Vec3 right = vec3_norm(vec3_cross(to_eye, down));
    const SetFace face = { at, right, vec3_norm(vec3_cross(right, to_eye)) };
    set_sign(set, &face, &(SetSign){ { 0, 0 }, vec2_scale(half_m, 2), SET_WATER, glyph, tone });
}

/* Signs that leave the spout one after the other and fall; the faster the longer, so that they
 * hang together as water does. They end on the water in the mouth, or on what is under it. */
static void add_stream(LookSet *set, const WaterKnocker *k, Vec3 axle, float time_s) {
    const float wide_m = STREAM_THIN_M * sqrtf(k->stream_kgps / 0.10f);
    const Vec3 runs = spout_way(k->way);
    const Vec3 from = vec3_add(vec3_add(axle, spout_end(k->way)),
                               (Vec3){ 0, 0, -KNOCKER_AXLE_UP_M - 0.6f * SPOUT_M });
    const float along = time_s * STREAM_SIGNS_PER_S;
    const int32_t newest = floor_to_i32(along);
    for (int32_t i = 0; i < 8; i++) {
        const float t = (along - (float)(newest - i)) / STREAM_SIGNS_PER_S;
        const float down_mps = GRAVITY_MPS2 * t;
        const Vec3 at = vec3_add(from, (Vec3){ runs.x * STREAM_MPS * t, runs.y * STREAM_MPS * t,
                                               -0.5f * GRAVITY_MPS2 * t * t });
        const Vec3 off = vec3_sub(at, axle);
        const float out_m = off.x * k->way.x + off.y * k->way.y;
        if (off.z < out_m * tanf(k->turn_rad)) { /* it is in the tube */
            break;
        }
        const float tall_m = fmaxf(0.55f * down_mps / STREAM_SIGNS_PER_S, 0.028f);
        add_water_sign(set, at, (Vec3){ 0, 0, -1 }, (Vec2){ wide_m, tall_m },
                       "|!|:"[hash_u32((uint32_t)(newest - i)) & 3u], 2.2f);
    }
}

static void add_drops(LookSet *set, const WaterKnocker *k, Vec3 origin, float alpha) {
    static const char HEAVY[] = "0oO%8o0", LIGHT[] = "o*:'o.";
    for (uint32_t i = 0; i < KNOCKER_DROPS; i++) {
        const KnockerDrop *drop = &k->drops[i];
        if (drop->kg <= 0) {
            continue;
        }
        const Vec3 at = vec3_sub(vec3_lerp(drop->prev, drop->at, alpha), origin);
        const float size = cbrtf(drop->kg / DROP_FULL_KG);
        const bool is_heavy = size > 0.6f;
        const float half_m = clampf(DROP_WIDE_M * size, SPRAY_WIDE_M, DROP_WIDEST_M);
        const float longer = 1 + 0.35f * fminf(vec3_len(drop->vel), 2);
        const Vec3 down = vec3_len(drop->vel) > 0.1f ? vec3_norm(drop->vel) : (Vec3){ 0, 0, -1 };
        add_water_sign(set, at, down, (Vec2){ half_m, half_m * longer },
                       is_heavy ? HEAVY[i % 7] : LIGHT[i % 6],
                       1.4f * (0.55f + 0.9f * hash_unit(0, 0, i)));
    }
}
