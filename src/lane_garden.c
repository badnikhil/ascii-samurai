#include "lane_garden.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "lane_set.h"
#include "look_lamps.h"
#include "set_build.h"

#define ROUND 16
#define GATE_EAVE_M 2.00f

/* A yotsume-gaki, the open fence of tea gardens: canes a hand apart, tied to three rails. */
#define CANE_APART_M 0.28f
#define CANE_M 0.080f
#define RAILS 3

typedef struct { /* a clipped shrub */
    Vec3 foot;
    Vec2 half_m;
    float up_m, flat; /* its height; the more, the flatter its top and the steeper its side */
    float rough, turned;
    uint8_t on_top; /* the stuff of some signs up there, and how many */
    float top_share;
    uint32_t seed;
} Mound;

typedef struct { /* flowers of a kind that stand together */
    Vec2 at_m;
    float half_m, high_m;
    int32_t stems, bloom_every;
    uint8_t bloom; /* its stuff */
    Vec2 bloom_m;
    float tone;
    uint32_t seed;
} Clump;

/* irises at the water, white asters in the grass */
#define CLUMPS 5
static const Clump FLOWERS[CLUMPS] = {
    { { -2.45f, -1.35f }, 0.42f, 0.55f, 40, 4, SET_IRIS, { 0.17f, 0.19f }, 2.2f, 41 },
    { { 3.55f, -2.95f }, 0.42f, 0.55f, 40, 4, SET_IRIS, { 0.17f, 0.19f }, 2.2f, 42 },
    { { -4.55f, 1.05f }, 0.34f, 0.58f, 26, 2, SET_PLASTER, { 0.13f, 0.15f }, 1.5f, 43 },
    { { 5.60f, 1.30f }, 0.40f, 0.58f, 30, 2, SET_PLASTER, { 0.13f, 0.15f }, 1.5f, 44 },
    { { -5.60f, -2.40f }, 0.36f, 0.58f, 26, 2, SET_PLASTER, { 0.13f, 0.15f }, 1.5f, 45 },
};

const Vec4 LANE_FENCE_LINES[LANE_FENCES] = {
    { -8.7f, 4.6f, -8.7f, -0.05f },
    { -8.7f, -1.75f, -8.7f, -4.6f },
    { 1.9f, 5.2f, 7.4f, 5.2f },
};
const Vec4 LANE_GATE_POSTS = { -8.7f, -0.20f, -8.7f, -1.60f };
const Vec4 LANE_ROCKS_M[LANE_ROCKS] = {
    { 4.45f, -1.10f, 0.80f, 0.95f },
    { 3.30f, -0.45f, 0.48f, 0.50f },
    { -2.75f, -3.00f, 0.66f, 0.70f },
};
const Vec4 LANE_SHRUBS_M[LANE_SHRUBS] = {
    { 5.9f, 3.9f, 0.70f, 0.85f },   { 4.9f, 4.2f, 0.50f, 0.60f },   { -7.7f, 1.3f, 0.60f, 0.72f },
    { -7.6f, -3.2f, 0.65f, 0.75f }, { 5.35f, -2.2f, 0.52f, 0.55f },
};

static const SetWeave GREY = { "%8&%0", SET_STONE, { 0.066f, 0.080f }, 1.2f, 0.20f };
static const SetWeave CANES = { "|||I", SET_BAMBOO, { 0.080f, 0.120f }, 2.0f, 0.20f };
static const SetWeave RAIL = { "==-=", SET_BAMBOO, { 0.080f, 0.090f }, 1.7f, 0.15f };
static const SetWeave TIMBER = { "|lH|", SET_WOOD, { 0.070f, 0.115f }, 1.9f, 0.15f };
static const SetWeave CROSSBAR = { "=", SET_WOOD, { 0.070f, 0.100f }, 1.2f, 0.15f };

static void add_shore(LookSet *set);
static void add_mound(LookSet *set, const Mound *mound, const SetWeave *weave);
static void add_mound_body(LookSet *set, const Mound *mound, uint8_t stuff);
static bool onto_mound(const Mound *mound, Vec3 to_eye, Vec3 *at);
static Vec3 mound_normal(const Mound *mound, Vec3 at);
static void add_sign_of_mound(LookSet *set, const Mound *mound, const SetWeave *weave, Vec3 at,
                              Vec3 normal, uint32_t seed);
static void add_stone_lantern(LookSet *set);
static void add_fence(LookSet *set, Vec4 line);
static void add_gate(LookSet *set);
static void add_gate_roof(LookSet *set, float x, float from, float to);
static void add_gate_leaf(LookSet *set, float x, float north);
static void add_flowers(LookSet *set, const Clump *clump);

void lane_garden_build(LookSet *set) {
    static const SetWeave LEAVES = { "&%8@&", SET_LEAF, { 0.072f, 0.084f }, 1.9f, 0.35f };
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        const Vec4 at = LANE_STONES[i];
        garden_flat_stone(set, (Vec3){ at.x, at.y, 0 }, (Vec3){ at.z, at.w, LANE_FLAG_UP_M },
                          900 + i);
    }
    for (int32_t i = 0; i < LANE_ROCKS; i++) {
        garden_boulder(set, LANE_ROCKS_M[i], 940 + i);
    }
    add_shore(set);
    for (int32_t i = 0; i < LANE_SHRUBS; i++) {
        const Vec4 lump = LANE_SHRUBS_M[i];
        const Mound shrub = { .foot = { lump.x, lump.y, 0 },
                              .half_m = { lump.z, 0.8f * lump.z },
                              .up_m = lump.w,
                              .flat = 2.2f,
                              .rough = 0.05f,
                              .turned = (float)i,
                              .on_top = SET_BLOSSOM,
                              .top_share = i % 2 == 0 ? 0.22f : 0,
                              .seed = 960 + (uint32_t)i };
        add_mound(set, &shrub, &LEAVES);
    }
    for (int32_t i = 0; i < LANE_FENCES; i++) {
        add_fence(set, LANE_FENCE_LINES[i]);
    }
    add_stone_lantern(set);
    add_gate(set);
    for (int32_t i = 0; i < CLUMPS; i++) {
        add_flowers(set, &FLOWERS[i]);
    }
}

/* A stone is a closed grey body, light above and dark at its side (mesh.glsl), and its signs follow
 * it: a line of them along the rim of its upper face, a few scars thrown inside. Signs in rows made
 * a grid of it that nobody took for a stone. */
static float stone_reach(float turn, int32_t seed) {
    const float turned = TAU_F * hash_unit(1, 1, (uint32_t)seed);
    return 1 + 0.07f * sinf(2 * turn + turned) + 0.05f * sinf(3 * turn + 2 * turned) +
           0.025f * sinf(5 * turn + 3 * turned);
}

static uint8_t stone_stuff(int32_t seed);
static void add_stone_rim(LookSet *set, Vec3 foot, Vec3 size, int32_t seed);
static void add_worn_signs(LookSet *set, Vec3 foot, Vec3 size, int32_t seed);

void garden_flat_stone(LookSet *set, Vec3 foot, Vec3 size, int32_t seed) {
    static const float OUT[] = { 0.001f, 0.93f, 1.0f, 1.03f }, UP[] = { 1.0f, 1.0f, 0.86f, -0.2f };
    Vec3 points[4 * ROUND];
    for (int32_t i = 0; i < 4 * ROUND; i++) {
        const float turn = TAU_F * (float)(i % ROUND) / ROUND;
        const float reach = OUT[i / ROUND] * stone_reach(turn, seed);
        points[i] = vec3_add(foot, (Vec3){ size.x * reach * cosf(turn), size.y * reach * sinf(turn),
                                           size.z * UP[i / ROUND] });
    }
    mesh_add_net(&set->mesh, &(MeshNet){ points, ROUND, 4, true, stone_stuff(seed), MESH_KEPT });
    add_stone_rim(set, foot, size, seed);
    add_worn_signs(set, foot, size, seed);
}

static uint8_t stone_stuff(int32_t seed) {
    return seed % 3 == 1 ? SET_WARM_STONE : SET_STONE;
}

static void add_stone_rim(LookSet *set, Vec3 foot, Vec3 size, int32_t seed) {
    const int32_t rim = (int32_t)(PI_F * (size.x + size.y) / 0.070f);
    for (int32_t i = 0; i < rim; i++) {
        const float turn = TAU_F * (float)i / (float)rim, out = 0.90f * stone_reach(turn, seed);
        const SetFace face = { vec3_add(foot, (Vec3){ size.x * out * cosf(turn),
                                                      size.y * out * sinf(turn), size.z + 0.002f }),
                               { -sinf(turn), cosf(turn), 0 },
                               { cosf(turn), sinf(turn), 0 } };
        set_sign(set, &face,
                 &(SetSign){ { 0, 0 }, { 0.075f, 0.110f }, stone_stuff(seed), '=', 1.7f });
    }
}

/* worn signs, each a little out of its row and turned its own way: a skin and no grid */
static void add_worn_signs(LookSet *set, Vec3 foot, Vec3 size, int32_t seed) {
    static const char SKIN[] = "%8&@0#%6";
    const uint8_t stuff = stone_stuff(seed);
    const float shade = 0.80f + 0.35f * hash_unit(7, 7, (uint32_t)seed);
    const float wide = 0.068f, deep = 0.092f;
    const int32_t cols = (int32_t)(size.x / wide) + 1, rows = (int32_t)(size.y / deep) + 1;
    for (int32_t iy = -rows; iy <= rows; iy++) {
        for (int32_t ix = -cols; ix <= cols; ix++) {
            const uint32_t by = hash2_u32(ix, iy, (uint32_t)seed);
            const Vec2 off = { wide * ((float)ix + 0.5f * (float)(iy & 1) +
                                       0.5f * (hash_unit(0, 1, by) - 0.5f)),
                               deep * ((float)iy + 0.7f * (hash_unit(0, 2, by) - 0.5f)) };
            const Vec2 share = { off.x / size.x, off.y / size.y };
            if (vec2_len(share) > 0.80f * stone_reach(atan2f(share.y, share.x), seed)) {
                continue;
            }
            const float turn = -0.52f + 1.1f * (hash_unit(0, 3, by) - 0.5f);
            const SetFace face = { vec3_add(foot, (Vec3){ off.x, off.y, size.z + 0.002f }),
                                   { cosf(turn), sinf(turn), 0 },
                                   { sinf(turn), -cosf(turn), 0 } };
            /* moss creeps in from one side */
            const float side = share.x * cosf((float)seed) + share.y * sinf((float)seed);
            const bool is_moss = seed % 5 < 3 && side + 0.35f * hash_unit(0, 5, by) > 0.62f;
            set_sign(set, &face,
                     &(SetSign){ { 0, 0 },
                                 { 0.084f, 0.122f },
                                 is_moss ? SET_MOSS : stuff,
                                 is_moss ? "%\"&*"[by >> 9 & 3u] : SKIN[by % (sizeof SKIN - 1)],
                                 shade * (0.45f + 0.70f * hash_unit(0, 4, by)) });
        }
    }
}

/* broken, not turned: few corners, each pushed in or out, so that the light falls on faces */
void garden_boulder(LookSet *set, Vec4 at_size, int32_t seed) {
    enum { COLS = 8, RINGS = 5, TRIES = 3 };
    static const float DOWN[RINGS] = { 0.001f, 0.42f, 0.85f, 1.25f, 1.62f };
    static const char MOSS[] = "%&*\"", SCARS[] = "%/&\\8o";
    Vec3 points[RINGS * COLS];
    for (int32_t i = 0; i < RINGS * COLS; i++) {
        const int32_t row = i / COLS;
        const float turn =
            TAU_F * ((float)(i % COLS) + 0.45f * hash_unit(i, 0, (uint32_t)seed)) / COLS;
        const float push = row == 0 ? 1 : 0.82f + 0.30f * hash_unit(i, 1, (uint32_t)seed);
        const float wide = at_size.z * powf(sinf(DOWN[row]), 0.75f) * push;
        points[i] =
            (Vec3){ at_size.x + wide * cosf(turn), at_size.y + 0.8f * wide * sinf(turn),
                    at_size.w * (cosf(DOWN[row]) + (row == 0 ? 0 : 0.10f * (push - 0.97f))) };
    }
    const MeshNet net = { points, COLS, RINGS, true, SET_STONE, MESH_KEPT };
    mesh_add_net(&set->mesh, &net);
    const int32_t count = (int32_t)(at_size.z * at_size.w * 1150);
    for (int32_t i = 0; i < count; i++) {
        const float u = hash_unit(i, 5, (uint32_t)seed), v = sqrtf(hash_unit(i, 6, (uint32_t)seed));
        const float bit = 0.02f, any = hash_unit(i, 7, (uint32_t)seed);
        const Vec3 at = mesh_net_at(&net, u, v);
        const Vec3 across =
            vec3_norm(vec3_sub(mesh_net_at(&net, u + bit, v), mesh_net_at(&net, u - bit, v)));
        Vec3 down = vec3_sub(mesh_net_at(&net, u, v + bit), mesh_net_at(&net, u, v - bit));
        const Vec3 normal = vec3_norm(vec3_cross(down, across));
        down = vec3_cross(across, normal);
        const SetFace face = { vec3_add(at, vec3_scale(normal, 0.01f)), across, down };
        /* moss lies on the side of the north, where the sun does not dry it */
        const bool is_moss =
            normal.z > 0.55f && sinf(4 * at.x + (float)seed) + 2 * (at.y - at_size.y) > 0.1f;
        const int32_t nth = (int32_t)(any * 9973);
        set_sign(set, &face,
                 &(SetSign){ { 0, 0 },
                             { 0.088f, 0.120f },
                             is_moss ? SET_MOSS : SET_STONE,
                             is_moss ? MOSS[nth % 4] : SCARS[nth % 6],
                             is_moss ? 1.3f : 0.25f + 1.05f * normal.z * normal.z });
    }
}

/* A row of field stones round the water, no two alike, open where the boulders and irises stand. */
int32_t lane_shore(ShoreStone stones[LANE_SHORE_MAX]) {
    const Vec4 pond = LANE_POND_M;
    float turn = 0.2f;
    int32_t count = 0;
    for (int32_t i = 0; turn < TAU_F + 0.1f && count < LANE_SHORE_MAX; i++) {
        const float half = 0.13f + 0.30f * powf(hash_unit(i, 0, 77), 1.6f);
        /* the water's edge, as pond_at in common.glsl has it */
        const float out = 1.03f - 0.07f * sinf(3 * turn + 1) - 0.04f * sinf(5 * turn);
        const Vec3 foot = { pond.x + pond.z * out * cosf(turn), pond.y + pond.w * out * sinf(turn),
                            -0.02f };
        bool is_free = i % 7 < 5; /* the grass comes down to the water between the groups */
        for (int32_t rock = 0; rock < LANE_ROCKS; rock++) {
            const Vec2 off = { foot.x - LANE_ROCKS_M[rock].x, foot.y - LANE_ROCKS_M[rock].y };
            is_free = is_free && vec2_len(off) > 0.8f * LANE_ROCKS_M[rock].z + 0.5f * half;
        }
        if (is_free) {
            stones[count++] = (ShoreStone){ foot,
                                            { half, (0.60f + 0.35f * hash_unit(i, 2, 77)) * half,
                                              0.06f + 0.055f * hash_unit(i, 1, 77) },
                                            1000 + i };
        }
        turn += 2.05f * half / hypotf(pond.z * sinf(turn), pond.w * cosf(turn));
    }
    return count;
}

static void add_shore(LookSet *set) {
    ShoreStone stones[LANE_SHORE_MAX];
    const int32_t count = lane_shore(stones);
    for (int32_t i = 0; i < count; i++) {
        garden_flat_stone(set, stones[i].foot, stones[i].size, stones[i].seed);
    }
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
    const float reach_m = fmaxf(mound->half_m.x, mound->half_m.y) * 1.3f;
    const Vec3 to_eye = look_to_eye(), right = look_picture_right();
    const Vec3 up = vec3_cross(to_eye, right);
    add_mound_body(set, mound, weave->stuff);
    const int32_t cols = (int32_t)(reach_m / weave->cell_m.x) + 1;
    const int32_t rows = (int32_t)((reach_m + mound->up_m) / weave->cell_m.y) + 1;
    for (int32_t iy = -rows; iy <= rows; iy++) {
        for (int32_t ix = -cols; ix <= cols; ix++) {
            const uint32_t by = hash2_u32(ix, iy, mound->seed);
            const float aside =
                (float)ix + 0.5f * (float)(iy & 1) + 0.6f * (hash_unit(0, 1, by) - 0.5f);
            const float high = (float)iy + 0.7f * (hash_unit(0, 2, by) - 0.5f);
            Vec3 at = vec3_add(mound->foot, vec3_add(vec3_scale(right, aside * weave->cell_m.x),
                                                     vec3_scale(up, high * weave->cell_m.y)));
            if (!onto_mound(mound, to_eye, &at)) {
                continue;
            }
            add_sign_of_mound(set, mound, weave, at, mound_normal(mound, at), by);
            MeshLetter *letter = &set->mesh.letters[set->mesh.letter_count - 1];
            letter->grain = vec3_scale(up, -1);
            letter->half_m.y *= 1.35f; /* the letter leaves its box half empty: rows close up */
        }
    }
}

static void add_mound_body(LookSet *set, const Mound *mound, uint8_t stuff) {
    enum { RINGS = 9 };
    Vec3 points[RINGS * ROUND];
    for (int32_t i = 0; i < RINGS * ROUND; i++) {
        const float share = sinf(0.5f * PI_F * fmaxf((float)(i / ROUND), 0.02f) / (RINGS - 1));
        const float turn = TAU_F * (float)(i % ROUND) / ROUND;
        const float wide = share * mound_reach(mound, turn);
        points[i] = vec3_add(mound->foot,
                             (Vec3){ wide * mound->half_m.x * cosf(turn),
                                     wide * mound->half_m.y * sinf(turn), mound_up(mound, share) });
    }
    mesh_add_net(&set->mesh, &(MeshNet){ points, ROUND, RINGS, true, stuff, MESH_KEPT });
}

/* Along the ray from the eye through `at` to where it meets the skin; false: it goes past, or meets
 * it under the ground. */
static bool onto_mound(const Mound *mound, Vec3 to_eye, Vec3 *at) {
    enum { STEPS = 120 };
    const float step_m = 0.012f;
    *at = vec3_add(*at, vec3_scale(to_eye, 0.5f * STEPS * step_m));
    for (int32_t step = 0; step < STEPS; step++) {
        if (mound_over(mound, *at) >= 0) {
            return at->z >= mound->foot.z;
        }
        *at = vec3_sub(*at, vec3_scale(to_eye, step_m));
    }
    return false;
}

static Vec3 mound_normal(const Mound *mound, Vec3 at) {
    const float a_bit = 0.02f, here = mound_over(mound, at);
    const Vec3 east = vec3_add(at, (Vec3){ a_bit, 0, 0 });
    const Vec3 north = vec3_add(at, (Vec3){ 0, a_bit, 0 });
    return vec3_norm(
        (Vec3){ here - mound_over(mound, east), here - mound_over(mound, north), a_bit });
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
    const float lit = fmaxf(vec3_dot(normal, vec3_norm((Vec3){ -0.75f, 0.1f, 1 })), 0);
    sign.tone *= mound->up_m < 0.15f ? 0.75f : 0.16f + 1.25f * lit * lit * lit * sqrtf(high);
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
    static const SetWeave CAP = { "%8&", SET_STONE, { 0.062f, 0.085f }, 1.0f, 0.15f };
    static const SetWeave SHINE = { "#@#8", SET_LANTERN, { 0.055f, 0.085f }, 0.75f, 0.1f };
    set_turned(set, LANE_LANTERN_M, ROOF, 8, 6, &CAP);
    const LampMark mark = look_lamps_mark(set);
    set_turned(set, LANE_LANTERN_M, BOX, 2, 6, &SHINE);
    set_turned(set, LANE_LANTERN_M, SHAFT, 8, 6, &GREY);
    for (int32_t i = 0; i < 6; i++) { /* the stone between the windows */
        const float turn = TAU_F * (float)i / 6;
        const Vec2 at = { LANE_LANTERN_M.x + 0.185f * cosf(turn),
                          LANE_LANTERN_M.y + 0.185f * sinf(turn) };
        set_box(set, (Vec3){ at.x - 0.03f, at.y - 0.03f, 0.90f },
                (Vec3){ at.x + 0.03f, at.y + 0.03f, 1.25f }, &GREY, &GREY);
    }
    set_lamp(set, vec3_add(LANE_LANTERN_M, (Vec3){ 0, 0, 1.12f }), 1.80f);
    look_lamps_is_flame(set);
    look_lamps_own(set, mark, 0);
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
    const float x = LANE_GATE_POSTS.x, north = LANE_GATE_POSTS.y, south = LANE_GATE_POSTS.w;
    const float over = 0.40f;
    for (int32_t i = 0; i < 2; i++) {
        const float y = i == 0 ? north : south;
        set_box(set, (Vec3){ x - 0.075f, y - 0.075f, 0.10f },
                (Vec3){ x + 0.075f, y + 0.075f, GATE_EAVE_M + 0.2f }, &TIMBER, &TIMBER);
        set_box(set, (Vec3){ x - 0.15f, y - 0.15f, 0 }, (Vec3){ x + 0.15f, y + 0.15f, 0.11f },
                &GREY, &GREY);
    }
    set_box(set, (Vec3){ x - 0.06f, south - 0.22f, 1.80f },
            (Vec3){ x + 0.06f, north + 0.22f, 1.92f }, &CROSSBAR, &CROSSBAR);
    add_gate_roof(set, x, north + over, south - over);
    add_gate_leaf(set, x, north);
}

static void add_gate_roof(LookSet *set, float x, float from, float to) {
    static const SetWeave THATCH = { "/|\\|!", SET_STRAW, { 0.060f, 0.115f }, 1.0f, 0.35f };
    static const SetWeave EDGE = { "|", SET_STRAW, { 0.050f, 0.110f }, 1.3f, 0.2f };
    const float eave = GATE_EAVE_M, ridge = 2.45f, out = 0.62f;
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
}

/* it stands along the way, hung on the north post */
static void add_gate_leaf(LookSet *set, float x, float north) {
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

/* A clump of flowers: each a stem with leaves at its foot, and on some of them the bloom. */
static void add_flowers(LookSet *set, const Clump *clump) {
    enum { PIECES = 4 };
    for (int32_t i = 0; i < clump->stems; i++) {
        const float turn = TAU_F * hash_unit(i, 0, clump->seed);
        const float out = clump->half_m * sqrtf(hash_unit(i, 1, clump->seed));
        const float high = clump->high_m * (0.75f + 0.40f * hash_unit(i, 2, clump->seed));
        const float part = high / PIECES;
        const SetFace stem = set_face_south(clump->at_m.x + out * cosf(turn),
                                            clump->at_m.y + out * sinf(turn), high);
        for (int32_t piece = 0; piece < PIECES; piece++) {
            set_sign(set, &stem,
                     &(SetSign){ { 0, part * ((float)piece + 0.5f) },
                                 { 0.075f, part },
                                 SET_LEAF,
                                 "|/\\|"[i & 3],
                                 2.6f - 0.4f * (float)piece });
        }
        if (i % clump->bloom_every == 0) {
            set_sign(set, &stem,
                     &(SetSign){ { 0, -0.04f }, clump->bloom_m, clump->bloom, '*', clump->tone });
        }
    }
}
