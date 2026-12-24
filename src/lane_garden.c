#include "lane_garden.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "lane_set.h"
#include "set_build.h"

#define ROUND 16

/* A yotsume-gaki, the open fence of tea gardens: canes a hand apart, tied to three rails. */
#define CANE_APART_M 0.28f
#define CANE_M 0.080f
#define RAILS 3

/* The camera never turns: as LOOK_YAW_RAD in look_frame. */
#define EYE_YAW_RAD (PI_F / 3)
#define EYE_DOWN_RAD 0.84f

typedef struct { /* a stone, a rock, a clipped shrub, the water in a bowl */
    Vec3 foot;
    Vec2 half_m;
    float up_m, flat; /* its height; the more, the flatter its top and the steeper its side */
    float rough, turned;
    uint8_t on_top; /* the stuff of some signs up there, and how many */
    float top_share;
    uint32_t seed;
} Mound;

const Vec4 LANE_FENCE_LINES[LANE_FENCES] = {
    { -8.7f, 4.6f, -8.7f, -0.05f },
    { -8.7f, -1.75f, -8.7f, -4.6f },
    { 1.9f, 5.2f, 7.4f, 5.2f },
};
const Vec4 LANE_GATE_POSTS = { -8.7f, -0.20f, -8.7f, -1.60f };
const Vec4 LANE_ROCKS_M[LANE_ROCKS] = {
    { 4.35f, -1.35f, 0.62f, 0.58f },  { 3.60f, -0.65f, 0.36f, 0.30f },
    { -2.35f, -3.00f, 0.44f, 0.40f }, { -1.60f, -3.75f, 0.28f, 0.20f },
    { 2.70f, -4.15f, 0.55f, 0.42f },  { 3.55f, -3.75f, 0.30f, 0.22f },
    { -2.75f, -2.35f, 0.24f, 0.18f },
};
const Vec4 LANE_SHRUBS_M[LANE_SHRUBS] = {
    { 5.9f, 3.9f, 0.70f, 0.85f },   { 4.9f, 4.2f, 0.50f, 0.60f },   { -7.7f, 1.3f, 0.60f, 0.72f },
    { -7.6f, -3.2f, 0.65f, 0.75f }, { 5.35f, -2.2f, 0.52f, 0.55f },
};
const Vec3 LANE_BASIN_M = { 2.75f, 3.25f, 0 };

static const SetWeave GREY = { "%8&%0", SET_STONE, { 0.066f, 0.090f }, 1.2f, 0.20f };
static const SetWeave CANES = { "|||I", SET_BAMBOO, { 0.080f, 0.120f }, 2.0f, 0.20f };
static const SetWeave RAIL = { "==-=", SET_BAMBOO, { 0.080f, 0.090f }, 1.7f, 0.15f };
static const SetWeave TIMBER = { "|lH|", SET_WOOD, { 0.070f, 0.115f }, 1.9f, 0.15f };
static const SetWeave CROSSBAR = { "=", SET_WOOD, { 0.070f, 0.100f }, 1.2f, 0.15f };

static void add_mound(LookSet *set, const Mound *mound, const SetWeave *weave);
static void add_sign_of_mound(LookSet *set, const Mound *mound, const SetWeave *weave, Vec3 at,
                              Vec3 normal, uint32_t seed);
static void add_stone_lantern(LookSet *set);
static void add_fence(LookSet *set, Vec4 line);
static void add_gate(LookSet *set);
static void add_basin(LookSet *set);
static void add_irises(LookSet *set, Vec2 middle, uint32_t seed);

void lane_garden_build(LookSet *set) {
    static const SetWeave LEAVES = { "&%8@&", SET_LEAF, { 0.075f, 0.095f }, 1.5f, 0.35f };
    static const SetWeave WORN = { "%8&0%", SET_STONE, { 0.068f, 0.092f }, 1.0f, 0.25f };
    for (int32_t i = 0; i < LANE_FLAGS + LANE_ROCKS + LANE_SHRUBS; i++) {
        const uint32_t seed = 900 + (uint32_t)i;
        Mound mound = { .rough = 0.07f, .turned = TAU_F * hash_unit(1, 1, seed), .seed = seed };
        const SetWeave *weave = &WORN;
        if (i < LANE_FLAGS) {
            const Vec4 stone = LANE_STONES[i];
            mound.foot = (Vec3){ stone.x, stone.y, 0 };
            mound.half_m = (Vec2){ stone.z, stone.w };
            mound.up_m = 0.09f;
            mound.flat = 6;
        } else {
            const bool is_rock = i < LANE_FLAGS + LANE_ROCKS;
            const Vec4 lump =
                is_rock ? LANE_ROCKS_M[i - LANE_FLAGS] : LANE_SHRUBS_M[i - LANE_FLAGS - LANE_ROCKS];
            weave = is_rock ? &GREY : &LEAVES;
            mound.foot = (Vec3){ lump.x, lump.y, 0 };
            mound.half_m = (Vec2){ lump.z, 0.8f * lump.z };
            mound.up_m = lump.w;
            mound.flat = is_rock ? 2.6f : 2.2f;
            mound.rough = is_rock ? 0.12f : 0.05f;
            mound.on_top = is_rock ? SET_MOSS : SET_BLOSSOM;
            mound.top_share = i % 2 == 1 ? 0 : is_rock ? 0.55f : 0.22f;
        }
        add_mound(set, &mound, weave);
    }
    for (int32_t i = 0; i < LANE_FENCES; i++) {
        add_fence(set, LANE_FENCE_LINES[i]);
    }
    add_stone_lantern(set);
    add_gate(set);
    add_basin(set);
    add_irises(set, (Vec2){ -2.45f, -1.35f }, 41);
    add_irises(set, (Vec2){ 3.55f, -2.95f }, 42);
}

/* how high the mound is over its foot at a share of its breadth, and how far it reaches that way */
static float mound_up(const Mound *mound, float share) {
    return mound->up_m * powf(fmaxf(1 - powf(share, mound->flat), 0), 0.5f);
}

static float mound_reach(const Mound *mound, float turn) {
    return 1 + mound->rough *
                   (sinf(2 * turn + mound->turned) + 0.6f * sinf(3 * turn + 2 * mound->turned));
}

/* over 0 where the point lies under its skin */
static float mound_over(const Mound *mound, Vec3 at) {
    const Vec2 off = { (at.x - mound->foot.x) / mound->half_m.x,
                       (at.y - mound->foot.y) / mound->half_m.y };
    const float share = vec2_len(off) / mound_reach(mound, atan2f(off.y, off.x));
    return share >= 1 ? -1 : mound_up(mound, share) - (at.z - mound->foot.z);
}

/* Its body, and signs in upright rows as the eye sees them, each where its ray meets the skin:
 * signs that follow the form itself run in rings and make a target of every stone. */
static void add_mound(LookSet *set, const Mound *mound, const SetWeave *weave) {
    enum { RINGS = 9, STEPS = 120 };
    const float step_m = 0.012f, reach_m = fmaxf(mound->half_m.x, mound->half_m.y) * 1.3f;
    const Vec3 to_eye = { -cosf(EYE_YAW_RAD) * cosf(EYE_DOWN_RAD),
                          -sinf(EYE_YAW_RAD) * cosf(EYE_DOWN_RAD), sinf(EYE_DOWN_RAD) };
    const Vec3 right = { sinf(EYE_YAW_RAD), -cosf(EYE_YAW_RAD), 0 };
    const Vec3 up = vec3_cross(to_eye, right);
    Vec3 points[RINGS * ROUND];
    for (int32_t i = 0; i < RINGS * ROUND; i++) {
        const float share = sinf(0.5f * PI_F * fmaxf((float)(i / ROUND), 0.02f) / (RINGS - 1));
        const float turn = TAU_F * (float)(i % ROUND) / ROUND;
        const float wide = share * mound_reach(mound, turn);
        points[i] = vec3_add(mound->foot,
                             (Vec3){ wide * mound->half_m.x * cosf(turn),
                                     wide * mound->half_m.y * sinf(turn), mound_up(mound, share) });
    }
    mesh_add_net(&set->mesh, &(MeshNet){ points, ROUND, RINGS, true, weave->stuff, MESH_KEPT });
    const int32_t cols = (int32_t)(reach_m / weave->cell_m.x) + 1;
    const int32_t rows = (int32_t)((reach_m + mound->up_m) / weave->cell_m.y) + 1;
    for (int32_t iy = -rows; iy <= rows; iy++) {
        for (int32_t ix = -cols; ix <= cols; ix++) {
            Vec3 at = vec3_add(mound->foot, vec3_add(vec3_scale(right, (float)ix * weave->cell_m.x),
                                                     vec3_scale(up, (float)iy * weave->cell_m.y)));
            at = vec3_add(at, vec3_scale(to_eye, 0.5f * STEPS * step_m));
            int32_t step = 0;
            while (step < STEPS && mound_over(mound, at) < 0) {
                at = vec3_sub(at, vec3_scale(to_eye, step_m));
                step++;
            }
            if (step == STEPS || at.z < mound->foot.z) {
                continue;
            }
            const float a_bit = 0.02f, here = mound_over(mound, at);
            const Vec3 east = vec3_add(at, (Vec3){ a_bit, 0, 0 });
            const Vec3 north = vec3_add(at, (Vec3){ 0, a_bit, 0 });
            const Vec3 normal = vec3_norm(
                (Vec3){ here - mound_over(mound, east), here - mound_over(mound, north), a_bit });
            add_sign_of_mound(set, mound, weave, at, normal, hash2_u32(ix, iy, mound->seed));
            set->mesh.letters[set->mesh.letter_count - 1].grain = vec3_scale(up, -1);
        }
    }
}

/* bright towards the sky, dark at the foot; on its upper side some are moss or blossoms */
static void add_sign_of_mound(LookSet *set, const Mound *mound, const SetWeave *weave, Vec3 at,
                              Vec3 normal, uint32_t seed) {
    const float high = (at.z - mound->foot.z) / mound->up_m;
    SetSign sign = { { 0, 0 },
                     weave->cell_m,
                     weave->stuff,
                     weave->signs[seed % strlen(weave->signs)],
                     weave->tone * (1 + weave->uneven * (2 * hash_unit(1, 0, seed) - 1)) };
    sign.tone *= 0.30f + 0.80f * normal.z * normal.z * high;
    if (high > 0.55f && hash_unit(2, 0, seed) < mound->top_share) {
        sign.stuff = mound->on_top;
        sign.tone *= mound->on_top == SET_BLOSSOM ? 1.7f : 1.0f;
        sign.glyph = mound->on_top == SET_BLOSSOM ? '*' : sign.glyph;
    }
    /* a face that looks along the normal, so that the sign has it */
    const Vec3 right = vec3_norm(vec3_cross((Vec3){ 0.01f, 1, 0 }, normal));
    const SetFace face = { at, right, vec3_cross(right, normal) };
    set_sign(set, &face, &sign);
}

/* foot, shaft, plate, a box with a window to each side, a wide roof, a bud on it */
static void add_stone_lantern(LookSet *set) {
    static const Vec2 ROOF[] = { { 0.02f, 1.78f }, { 0.07f, 1.70f }, { 0.04f, 1.61f },
                                 { 0.12f, 1.55f }, { 0.25f, 1.42f }, { 0.42f, 1.32f },
                                 { 0.42f, 1.25f }, { 0.17f, 1.24f } };
    static const Vec2 BOX[] = { { 0.185f, 1.24f }, { 0.185f, 0.90f } };
    static const Vec2 SHAFT[] = { { 0.19f, 0.90f }, { 0.30f, 0.86f }, { 0.28f, 0.77f },
                                  { 0.12f, 0.68f }, { 0.11f, 0.26f }, { 0.22f, 0.20f },
                                  { 0.36f, 0.14f }, { 0.38f, 0.0f } };
    static const SetWeave CAP = { "%8&", SET_STONE, { 0.062f, 0.085f }, 1.35f, 0.15f };
    static const SetWeave SHINE = { "#@#8", SET_LANTERN, { 0.055f, 0.085f }, 1.1f, 0.1f };
    set_turned(set, LANE_LANTERN_M, ROOF, 8, 6, &CAP);
    set_turned(set, LANE_LANTERN_M, BOX, 2, 6, &SHINE);
    set_turned(set, LANE_LANTERN_M, SHAFT, 8, 6, &GREY);
    for (int32_t i = 0; i < 6; i++) { /* the stone between the windows */
        const float turn = TAU_F * (float)i / 6;
        const Vec2 at = { LANE_LANTERN_M.x + 0.185f * cosf(turn),
                          LANE_LANTERN_M.y + 0.185f * sinf(turn) };
        set_box(set, (Vec3){ at.x - 0.03f, at.y - 0.03f, 0.90f },
                (Vec3){ at.x + 0.03f, at.y + 0.03f, 1.25f }, &GREY, &GREY);
    }
    set_lamp(set, vec3_add(LANE_LANTERN_M, (Vec3){ -0.15f, -0.25f, 1.05f }), 0.95f);
}

/* along x or along y */
static void add_fence(LookSet *set, Vec4 line) {
    const bool is_along_x = fabsf(line.z - line.x) > fabsf(line.w - line.y);
    const float long_m = is_along_x ? fabsf(line.z - line.x) : fabsf(line.w - line.y);
    const float north = fmaxf(line.y, line.w);
    const int32_t canes = (int32_t)(long_m / CANE_APART_M);
    for (int32_t i = 0; i <= canes; i++) {
        const bool is_post = i % 8 == 0 || i == canes;
        const float at = long_m * (float)i / (float)canes, half = is_post ? 0.05f : 0.5f * CANE_M;
        const float top = is_post ? LANE_FENCE_M + 0.12f
                                  : LANE_FENCE_M - 0.10f * hash_unit(i, 0, (uint32_t)canes);
        const Vec2 foot = is_along_x ? (Vec2){ line.x + at, line.y } : (Vec2){ line.x, north - at };
        set_box(set, (Vec3){ foot.x - half, foot.y - half, 0 },
                (Vec3){ foot.x + half, foot.y + half, top }, is_post ? &TIMBER : &CANES,
                is_post ? &TIMBER : &CANES);
    }
    for (int32_t i = 0; i < RAILS; i++) {
        const float up = 0.26f + 0.29f * (float)i, off = 0.5f * CANE_M + 0.015f;
        const SetFace rail = is_along_x ? set_face_south(line.x, line.y - off, up)
                                        : set_face_west(line.x - off, north, up);
        set_cover(set, &rail, (Vec2){ long_m, 0.085f }, &RAIL);
    }
}

/* two posts, a bar, a small roof of straw across the way, and one low leaf of canes pushed open */
static void add_gate(LookSet *set) {
    static const SetWeave THATCH = { "/|\\|!", SET_STRAW, { 0.060f, 0.115f }, 1.0f, 0.35f };
    static const SetWeave EDGE = { "|", SET_STRAW, { 0.050f, 0.110f }, 1.3f, 0.2f };
    const float x = LANE_GATE_POSTS.x, north = LANE_GATE_POSTS.y, south = LANE_GATE_POSTS.w;
    const float eave = 2.00f, ridge = 2.45f, out = 0.62f, over = 0.40f;
    for (int32_t i = 0; i < 2; i++) {
        const float y = i == 0 ? north : south;
        set_box(set, (Vec3){ x - 0.075f, y - 0.075f, 0.10f },
                (Vec3){ x + 0.075f, y + 0.075f, eave + 0.2f }, &TIMBER, &TIMBER);
        set_box(set, (Vec3){ x - 0.15f, y - 0.15f, 0 }, (Vec3){ x + 0.15f, y + 0.15f, 0.11f },
                &GREY, &GREY);
    }
    set_box(set, (Vec3){ x - 0.06f, south - 0.22f, 1.80f },
            (Vec3){ x + 0.06f, north + 0.22f, 1.92f }, &CROSSBAR, &CROSSBAR);
    const float from = north + over, to = south - over;
    const Vec3 west[4] = {
        { x, from, ridge }, { x, to, ridge }, { x - out, from, eave }, { x - out, to, eave }
    };
    const Vec3 rim[4] = {
        west[2], west[3], { x - out, from, eave - 0.13f }, { x - out, to, eave - 0.13f }
    };
    const Vec3 east[4] = {
        { x, to, ridge }, { x, from, ridge }, { x + out, to, eave }, { x + out, from, eave }
    };
    const Vec3 end[4] = { { x - 0.02f, to, ridge },
                          { x + 0.02f, to, ridge },
                          { x - out, to, eave - 0.13f },
                          { x + out, to, eave - 0.13f } };
    set_net(set, west, 2, 2, false, &THATCH);
    set_net(set, rim, 2, 2, false, &EDGE);
    set_net(set, east, 2, 2, false, &THATCH);
    set_net(set, end, 2, 2, false, &EDGE);
    set_box(set, (Vec3){ x - 0.09f, to - 0.05f, ridge - 0.04f },
            (Vec3){ x + 0.09f, from + 0.05f, ridge + 0.08f }, &CROSSBAR, &CROSSBAR);
    /* the leaf stands along the way, hung on the north post */
    for (int32_t i = 0; i < 7; i++) {
        const float at = x + 0.12f + 0.13f * (float)i;
        set_box(set, (Vec3){ at, north - 0.03f, 0.18f },
                (Vec3){ at + CANE_M, north + 0.02f, 1.15f }, &CANES, &CANES);
    }
    for (int32_t i = 0; i < 2; i++) {
        const SetFace rail = set_face_south(x + 0.08f, north - 0.045f, 0.42f + 0.55f * (float)i);
        set_cover(set, &rail, (Vec2){ 0.92f, 0.06f }, &RAIL);
    }
}

/* tsukubai: a round stone that holds water, a cane that brings it, a ladle across */
static void add_basin(LookSet *set) {
    static const Vec2 BOWL[] = {
        { 0.24f, 0.50f }, { 0.36f, 0.52f }, { 0.41f, 0.40f }, { 0.40f, 0.18f }, { 0.34f, 0.0f }
    };
    static const SetWeave RIPPLES = { "~-~", SET_WATER, { 0.075f, 0.080f }, 2.2f, 0.2f };
    const Vec3 at = LANE_BASIN_M;
    set_turned(set, at, BOWL, 5, 14, &GREY);
    const Mound water = { .foot = vec3_add(at, (Vec3){ 0, 0, 0.44f }),
                          .half_m = { 0.27f, 0.27f },
                          .up_m = 0.03f,
                          .flat = 8,
                          .seed = 7 };
    add_mound(set, &water, &RIPPLES);
    set_box(set, vec3_add(at, (Vec3){ -0.04f, 0.50f, 0 }),
            vec3_add(at, (Vec3){ 0.04f, 0.58f, 0.95f }), &CANES, &CANES);
    set_box(set, vec3_add(at, (Vec3){ -0.03f, 0.08f, 0.78f }),
            vec3_add(at, (Vec3){ 0.03f, 0.60f, 0.84f }), &CANES, &CANES);
    set_box(set, vec3_add(at, (Vec3){ -0.42f, -0.10f, 0.53f }),
            vec3_add(at, (Vec3){ 0.30f, -0.05f, 0.57f }), &RAIL, &RAIL);
}

/* upright leaves in a clump at the water, a few violet flowers over them */
static void add_irises(LookSet *set, Vec2 middle, uint32_t seed) {
    enum { STEMS = 40, PIECES = 4 };
    for (int32_t i = 0; i < STEMS; i++) {
        const float turn = TAU_F * hash_unit(i, 0, seed),
                    out = 0.42f * sqrtf(hash_unit(i, 1, seed));
        const float high = 0.40f + 0.28f * hash_unit(i, 2, seed);
        const SetFace stem =
            set_face_south(middle.x + out * cosf(turn), middle.y + out * sinf(turn), high);
        for (int32_t piece = 0; piece < PIECES; piece++) {
            const float part = high / PIECES;
            set_sign(set, &stem,
                     &(SetSign){ { 0, part * ((float)piece + 0.5f) },
                                 { 0.075f, part },
                                 SET_LEAF,
                                 "|/\\|"[i & 3],
                                 2.6f - 0.4f * (float)piece });
        }
        if (i % 4 == 0) {
            set_sign(set, &stem,
                     &(SetSign){ { 0, -0.04f }, { 0.17f, 0.19f }, SET_IRIS, '*', 2.2f });
        }
    }
}
