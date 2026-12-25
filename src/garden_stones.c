#include "garden_stones.h"

#include <math.h>

#include "hash.h"
#include "set_build.h"

#define ROUND 16

static uint8_t stone_stuff(int32_t seed);
static void add_stone_rim(LookSet *set, Vec3 foot, Vec3 size, int32_t seed);
static void add_worn_signs(LookSet *set, Vec3 foot, Vec3 size, int32_t seed);

/* A stone is a closed grey body, light above and dark at its side (mesh.glsl), and its signs follow
 * it: a line of them along the rim of its upper face, a few scars thrown inside. Signs in rows made
 * a grid of it that nobody took for a stone. */
static float stone_reach(float turn, int32_t seed) {
    const float turned = TAU_F * hash_unit(1, 1, (uint32_t)seed);
    return 1 + 0.07f * sinf(2 * turn + turned) + 0.05f * sinf(3 * turn + 2 * turned) +
           0.025f * sinf(5 * turn + 3 * turned);
}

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
