#include "lane_set.h"

#include <math.h>

#include "hash.h"
#include "lane_garden.h"
#include "lane_house.h"

#define ROUND 16
#define NEEDLES_PER_CLOUD 520
#define CLOUDS 9

const Vec4 LANE_STONES[LANE_FLAGS] = {
    { -7.6f, -0.9f, 0.42f, 0.30f }, { -6.7f, -0.55f, 0.36f, 0.33f }, { -5.8f, -0.7f, 0.45f, 0.30f },
    { -4.8f, -0.3f, 0.38f, 0.30f }, { -3.9f, 0.1f, 0.44f, 0.34f },   { -3.0f, 0.15f, 0.36f, 0.28f },
    { -2.1f, 0.5f, 0.42f, 0.33f },  { -1.2f, 0.45f, 0.36f, 0.30f },  { -1.9f, 1.35f, 0.50f, 0.30f },
    { -0.2f, 0.75f, 0.42f, 0.28f }, { 0.85f, 0.9f, 0.38f, 0.33f },   { 1.95f, 1.35f, 0.42f, 0.30f },
    { 3.0f, 1.9f, 0.36f, 0.30f },
};
const Vec3 LANE_PINE_M = { 4.7f, 0.3f, 0 }, LANE_LANTERN_M = { 2.55f, 0.15f, 0 };

static void add_pine(LookSet *set);
static void add_cloud(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed);

void lane_dress(LookSet *set) {
    const Vec2 at = LANE_AT_M;
    set->at = (Vec3){ at.x, at.y, 0 };
    set->pond = (Vec4){ 0.75f, -2.2f, 3.4f, 1.95f };
    lane_house_build(set);
    lane_garden_build(set);
    add_pine(set);
}

/* a trunk that leans and turns back, and clouds of needles on its boughs */
static void add_pine(LookSet *set) {
    static const Vec3 TRUNK[] = { { 0.45f, 0.15f, 3.45f },  { 0.10f, 0.10f, 2.75f },
                                  { -0.45f, 0.05f, 2.05f }, { -0.50f, 0.0f, 1.45f },
                                  { -0.10f, 0.0f, 0.80f },  { 0.05f, 0.0f, 0.35f },
                                  { 0, 0, -0.05f } };
    static const float THICK_M[] = { 0.04f, 0.075f, 0.10f, 0.12f, 0.14f, 0.17f, 0.25f };
    static const struct {
        Vec3 at;
        Vec2 half_m;
    } PADS[CLOUDS] = { { { 0.50f, 0.15f, 3.60f }, { 0.75f, 0.30f } },
                       { { -0.35f, 0.40f, 3.15f }, { 0.70f, 0.24f } },
                       { { 1.15f, -0.15f, 2.95f }, { 0.75f, 0.24f } },
                       { { -1.25f, -0.10f, 2.45f }, { 0.85f, 0.26f } },
                       { { 0.55f, -0.65f, 2.40f }, { 0.70f, 0.22f } },
                       { { 0.75f, 0.85f, 2.55f }, { 0.75f, 0.22f } },
                       { { -1.55f, 0.65f, 1.95f }, { 0.65f, 0.20f } },
                       { { -1.15f, -0.95f, 1.75f }, { 0.65f, 0.20f } },
                       { { 1.35f, 0.25f, 1.95f }, { 0.60f, 0.18f } } };
    MeshRing rings[7];
    Vec3 points[7 * ROUND];
    for (int32_t i = 0; i < 7; i++) {
        rings[i] = (MeshRing){ vec3_add(LANE_PINE_M, TRUNK[i]),
                               { THICK_M[i], 0, 0 },
                               { 0, THICK_M[i], 0 } };
    }
    mesh_net_round(rings, 7, 10, points);
    const MeshNet net = { points, 10, 7, true, THING_BARK, MESH_KEPT + 700 };
    mesh_add_net(&set->mesh, &net);
    mesh_add_letters(&set->mesh, &net, (Vec2){ 0.05f, 0.09f });
    for (int32_t i = 0; i < CLOUDS; i++) {
        add_cloud(set, vec3_add(LANE_PINE_M, PADS[i].at), PADS[i].half_m, 710 + (uint32_t)i);
    }
}

/* a dark cushion, and needles that stand out of it */
static void add_cloud(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed) {
    static const Vec2 CUSHION[] = {
        { 0.02f, 0.8f }, { 0.45f, 0.6f }, { 0.72f, 0.1f }, { 0.4f, -0.3f }, { 0.02f, -0.4f }
    };
    MeshRing rings[5];
    Vec3 points[5 * ROUND];
    for (int32_t i = 0; i < 5; i++) {
        const float wide = half_m.x * CUSHION[i].x;
        rings[i] = (MeshRing){ { middle.x, middle.y, middle.z + half_m.y * CUSHION[i].y },
                               { wide, 0, 0 },
                               { 0, wide, 0 } };
    }
    mesh_net_round(rings, 5, ROUND, points);
    const MeshNet net = { points, ROUND, 5, true, THING_NEEDLE, MESH_KEPT + seed };
    mesh_add_net(&set->mesh, &net);
    const int32_t count = (int32_t)(NEEDLES_PER_CLOUD * half_m.x * half_m.x / 0.5f);
    for (int32_t i = 0; i < count && set->mesh.letter_count < set->mesh.letter_max; i++) {
        const float turn = TAU_F * hash_unit(i, 0, seed), out = sqrtf(hash_unit(i, 1, seed));
        const float up = 0.9f * sqrtf(fmaxf(1 - out * out, 0));
        /* the rim is frayed into tufts */
        const float reach = half_m.x * out * (0.88f + 0.16f * sinf(7 * turn + (float)seed));
        const Vec3 away = vec3_norm(
            (Vec3){ cosf(turn) * (0.25f + out), sinf(turn) * (0.25f + out), 0.75f - 0.35f * out });
        const Vec3 loose = { hash_unit(i, 2, seed) - 0.5f, hash_unit(i, 3, seed) - 0.5f,
                             hash_unit(i, 4, seed) - 0.5f };
        const Vec3 along = vec3_norm(vec3_add(away, vec3_scale(loose, 0.9f)));
        set->mesh.letters[set->mesh.letter_count++] = (MeshLetter){
            .pos = { middle.x + reach * cosf(turn), middle.y + reach * sinf(turn),
                     middle.z + half_m.y * up },
            .normal = away,
            .grain = vec3_scale(along, -1),
            .half_m = { 0.008f, 0.075f + 0.03f * hash_unit(i, 5, seed) },
            .place = { hash_unit(i, 6, seed), out },
            .seed = hash2_u32(i, 7, seed),
            .stuff = THING_NEEDLE,
        };
    }
}
