/* what stands between the houses: vegetables in rows, fences of bamboo, racks with fish on them,
 * the well, and the torii over the way to the shrine */
#include <math.h>

#include "village_faces.h"

#define ROW_M 0.78f /* from one row of vegetables to the next */
#define ROW_UP_M 0.17f
#define PLANT_M 0.36f
#define STAKE_UP_M 1.45f /* for beans */
#define STAKE_M 0.21f    /* from one cane of a fence to the next */
#define FENCE_UP_M 1.05f
#define POLE_UP_M 1.85f
#define FISH_M 0.36f
#define SHAPED_M 1.0f /* long things follow the ground in pieces of this length */
#define CART_WHEEL_M 0.52f
#define TORII_UP_M 3.9f
#define TORII_POST_M 0.17f

static void add_plot(Site3 *site);
static void add_row(Site3 *site, float y);
static void add_plant(Site3 *site, float x, float y, bool is_tall);
static void add_fence(Site3 *site, float long_m);
static void add_rack(Site3 *site);
static void add_fish(Site3 *site, float x, Vec2 at);
static void add_well(Site3 *site);
static void add_bucket(Site3 *site, Vec2 at);
static void add_bench(Site3 *site);
static void add_cart(Site3 *site);
static void add_wheel(Site3 *site, float x, float y);
static void add_torii(Site3 *site);
static void add_paper_rope(Site3 *site, float half_m, float up_m);
static void add_paper_lantern(Site3 *site, Vec3 hook);
static void add_lantern_post(Site3 *site);

void yard_add_faces(VillageLook *look, const Village *village, const Terrain *terrain) {
    Site3 site = { .look = look, .terrain = terrain, .seed = 0x7961u };
    for (int32_t i = 0; i < village->plot_count; i++) {
        site.plot = village->plots[i];
        add_plot(&site);
    }
    for (int32_t i = 0; i < village->fence_count; i++) {
        const Vec2 from = village->fences[i].from_m, by = vec2_sub(village->fences[i].to_m, from);
        site.plot = (Plot){ from, { 0, 0 }, atan2f(by.y, by.x) };
        add_fence(&site, vec2_len(by));
    }
    for (int32_t i = 0; i < village->rack_count; i++) {
        site.plot = village->racks[i];
        add_rack(&site);
    }
    if (village->has_well) {
        site.plot = village->well;
        site.base_m = ground_at(&(Site3){ .terrain = terrain, .plot = site.plot }, 0, 0);
        add_well(&site);
        for (int32_t i = 0; i < VILLAGE_BUCKETS; i++) {
            add_bucket(&site, plot_to_local(&site.plot, village_bucket_m(village, i)));
        }
        site.base_m = 0;
    }
    if (village->has_bench) {
        site.plot = village->bench;
        add_bench(&site);
    }
    if (village->has_cart) {
        site.plot = village->cart;
        site.base_m = ground_at(&(Site3){ .terrain = terrain, .plot = site.plot }, 0, 0);
        add_cart(&site);
        site.base_m = 0;
    }
    if (village->has_torii) {
        site.plot = village->torii;
        site.base_m = ground_at(&(Site3){ .terrain = terrain, .plot = site.plot }, 0, 0);
        add_torii(&site);
    }
    for (int32_t i = 0; i < village->post_count; i++) {
        const LanternPost *post = &village->posts[i];
        site.plot = (Plot){ post->foot_m, { 0, 0 }, post->arm_rad };
        site.base_m = terrain_height(terrain, post->foot_m.x, post->foot_m.y);
        add_lantern_post(&site);
    }
}

static void add_plot(Site3 *site) {
    const Vec2 half = site->plot.half_m;
    const int32_t rows = (int32_t)(2 * half.y / ROW_M);
    const bool has_stakes = any_of(site) < 0.35f;
    for (int32_t row = 0; row < rows; row++) {
        const float y = ((float)row + 0.5f - 0.5f * (float)rows) * ROW_M;
        add_row(site, y);
        const bool is_tall = has_stakes && row >= rows - 2; /* at the back, out of the light */
        for (float x = -half.x + 0.2f; x < half.x - 0.1f; x += PLANT_M * (is_tall ? 1.3f : 1)) {
            if (any_of(site) < 0.93f) {
                add_plant(site, x + 0.06f * any_of(site), y, is_tall);
            }
        }
    }
}

/* earth heaped into a ridge */
static void add_row(Site3 *site, float y) {
    static const Vec2 SHAPE[4] = {
        { -0.30f, 0.01f }, { -0.13f, ROW_UP_M }, { 0.13f, ROW_UP_M }, { 0.30f, 0.01f }
    };
    const float half = site->plot.half_m.x;
    const int32_t parts = (int32_t)ceilf(2 * half / SHAPED_M);
    for (int32_t i = 0; i < parts; i++) {
        const float x[2] = { lerpf(-half, half, (float)i / (float)parts),
                             lerpf(-half, half, (float)(i + 1) / (float)parts) };
        for (int32_t k = 0; k < 3; k++) {
            Vec3 corner[4];
            for (int32_t c = 0; c < 4; c++) {
                const Vec2 at = SHAPE[c < 2 ? k + 1 : k];
                corner[c] =
                    (Vec3){ x[c & 1], y + at.x, ground_at(site, x[c & 1], y + at.x) + at.y };
            }
            add_face(site, corner, FACE_SOIL);
        }
    }
}

static void add_plant(Site3 *site, float x, float y, bool is_tall) {
    const float ground = ground_at(site, x, y) + ROW_UP_M;
    if (is_tall) {
        const Vec3 foot = { x, y, ground - 0.1f }, top = { x, y + 0.1f, ground + STAKE_UP_M };
        add_beam(site, foot, top, 0.018f, FACE_CANE);
    }
    const int32_t leaves = is_tall ? 13 : 6;
    const float turn = TAU_F * any_of(site);
    for (int32_t i = 0; i < leaves; i++) {
        const float a = turn + TAU_F * (float)i / 6 + 0.5f * any_of(site);
        const float reach = 0.10f + 0.08f * any_of(site), up = is_tall ? 0.11f * (float)i : 0.02f;
        const Vec3 foot = { x + 0.03f * cosf(a), y + 0.03f * sinf(a), ground + up };
        const Vec3 tip = { x + reach * cosf(a), y + reach * sinf(a),
                           ground + up + 0.15f + 0.06f * any_of(site) };
        add_leaf(site, foot, tip, 0.050f, FACE_LEAF);
    }
}

/* posts, two rails, and canes tied to them */
static void add_fence(Site3 *site, float long_m) {
    const int32_t parts = (int32_t)ceilf(long_m / SHAPED_M);
    for (int32_t i = 0; i <= parts; i++) {
        const float x = long_m * (float)i / (float)parts,
                    next = long_m * (float)(i + 1) / (float)parts;
        const float ground = ground_at(site, x, 0);
        add_pole(site, (Vec3){ x, 0, ground - 0.2f }, (Vec3){ x, 0, ground + FENCE_UP_M + 0.08f },
                 (Vec2){ 0.055f, 0.045f }, FACE_WOOD);
        for (int32_t rail = 0; rail < 2 && i < parts; rail++) {
            const float up = rail ? 0.82f : 0.32f;
            add_beam(site, (Vec3){ x, -0.045f, ground + up },
                     (Vec3){ next, -0.045f, ground_at(site, next, 0) + up }, 0.028f, FACE_CANE);
        }
    }
    const int32_t canes = (int32_t)(long_m / STAKE_M);
    for (int32_t i = 0; i < canes; i++) {
        const float x = ((float)i + 0.5f) * STAKE_M + 0.03f * any_of(site), y = 0.03f;
        const float ground = ground_at(site, x, 0),
                    up = FENCE_UP_M * (0.90f + 0.14f * any_of(site));
        add_beam(site, (Vec3){ x, y, ground - 0.05f }, (Vec3){ x, y, ground + up }, 0.026f,
                 FACE_CANE);
    }
}

/* legs crossed at both ends and in the middle, three poles on them, and fish on the poles */
static void add_rack(Site3 *site) {
    static const Vec2 POLES[3] = { { 0, 1 },
                                   { -0.30f, 0.66f },
                                   { 0.30f, 0.66f } }; /* of the height */
    const Vec2 half = site->plot.half_m;
    for (int32_t i = -1; i <= 1; i++) {
        const float x = (float)i * (half.x - 0.15f), ground = ground_at(site, x, 0);
        for (int32_t s = -1; s <= 1; s += 2) {
            const float y = (float)s * half.y;
            add_beam(site, (Vec3){ x, y, ground - 0.15f },
                     (Vec3){ x, y * -0.14f, ground + POLE_UP_M + 0.22f }, 0.04f, FACE_WOOD);
        }
    }
    const float from = ground_at(site, -half.x, 0), to = ground_at(site, half.x, 0);
    for (int32_t i = 0; i < 3; i++) {
        const float y = POLES[i].x, up = POLES[i].y * POLE_UP_M;
        add_beam(site, (Vec3){ -half.x, y, from + up }, (Vec3){ half.x, y, to + up }, 0.03f,
                 FACE_CANE);
        for (float x = -half.x + 0.2f; x < half.x - 0.1f; x += FISH_M) {
            if (any_of(site) < 0.88f) {
                add_fish(site, x, (Vec2){ y, lerpf(from, to, 0.5f + 0.5f * x / half.x) + up });
            }
        }
    }
}

/* Hung up by its tail: the tail spreads, the body is widest in the middle. */
static void add_fish(Site3 *site, float x, Vec2 at) {
    static const Vec2 SHAPE[5] = { /* half as wide, and how far down */
                                   { 0.075f, 0 },
                                   { 0.022f, 0.20f },
                                   { 0.080f, 0.45f },
                                   { 0.075f, 0.70f },
                                   { 0.018f, 1 }
    };
    const float long_m = 0.44f + 0.08f * any_of(site), y = at.x - 0.04f;
    for (int32_t i = 0; i < 4; i++) {
        const float wide = SHAPE[i].x, next = SHAPE[i + 1].x;
        const float up = at.y - long_m * SHAPE[i].y, down = at.y - long_m * SHAPE[i + 1].y;
        add_face(site,
                 (Vec3[4]){ { x - wide, y, up },
                            { x + wide, y, up },
                            { x - next, y, down },
                            { x + next, y, down } },
                 FACE_FISH);
    }
}

/* a square of planks round the shaft, and a small roof over it with a bucket on a rope */
static void add_well(Site3 *site) {
    const float half = site->plot.half_m.x, up = 0.78f, thick = 0.10f;
    for (int32_t i = 0; i < 4; i++) {
        const float s = i & 1 ? 1.0f : -1.0f;
        const bool is_x = i < 2;
        const Vec3 low =
            is_x ? (Vec3){ -half - 0.1f, s * half, -0.3f } : (Vec3){ s * half, -half, -0.3f };
        const Vec3 high = is_x ? (Vec3){ half + 0.1f, s * (half - thick), up }
                               : (Vec3){ s * (half - thick), half, up - 0.06f };
        add_box(site, low, high, FACE_BOARDS);
    }
    add_face(site,
             (Vec3[4]){ { -half, half, 0.25f },
                        { half, half, 0.25f },
                        { -half, -half, 0.25f },
                        { half, -half, 0.25f } },
             FACE_DARK);
    for (int32_t s = -1; s <= 1; s += 2) {
        const float x = (float)s * (half + 0.12f);
        add_box(site, (Vec3){ x - 0.06f, -0.06f, -0.3f }, (Vec3){ x + 0.06f, 0.06f, 2.25f },
                FACE_WOOD);
    }
    add_beam(site, (Vec3){ -half - 0.3f, 0, 2.0f }, (Vec3){ half + 0.3f, 0, 2.0f }, 0.06f,
             FACE_WOOD);
    const float x = half + 0.42f, y = 0.72f, ridge = 2.55f, eave = 2.08f;
    for (int32_t s = -1; s <= 1; s += 2) {
        const float t = (float)s;
        add_face(site,
                 (Vec3[4]){ { t * x, 0, ridge },
                            { t * -x, 0, ridge },
                            { t * x, t * y, eave },
                            { t * -x, t * y, eave } },
                 FACE_BOARDS);
    }
    add_beam(site, (Vec3){ -x, 0, ridge }, (Vec3){ x, 0, ridge }, 0.055f, FACE_WOOD);
    add_beam(site, (Vec3){ 0.05f, 0, 2.0f }, (Vec3){ 0.05f, 0, 1.12f }, 0.014f, FACE_CANE);
    add_pole(site, (Vec3){ 0.05f, 0, 0.84f }, (Vec3){ 0.05f, 0, 1.12f }, (Vec2){ 0.12f, 0.15f },
             FACE_WOOD);
}

/* staves, a hoop, water in it, and a handle over it */
static void add_bucket(Site3 *site, Vec2 at) {
    const float x = at.x, y = at.y, ground = ground_at(site, x, y), wide = VILLAGE_BUCKET_HALF_M;
    const float top = ground + VILLAGE_BUCKET_TALL_M;
    add_pole(site, (Vec3){ x, y, ground - 0.05f }, (Vec3){ x, y, top },
             (Vec2){ wide * 0.84f, wide }, FACE_BOARDS);
    add_pole(site, (Vec3){ x, y, ground + 0.19f }, (Vec3){ x, y, ground + 0.24f },
             (Vec2){ wide * 1.03f, wide * 1.05f }, FACE_CANE);
    const float in = 0.66f * wide, water = top - 0.03f, grip = top + 0.15f;
    add_face(site,
             (Vec3[4]){ { x - in, y + in, water },
                        { x + in, y + in, water },
                        { x - in, y - in, water },
                        { x + in, y - in, water } },
             FACE_DARK);
    for (int32_t s = -1; s <= 1; s += 2) {
        const float side = x + (float)s * wide;
        add_beam(site, (Vec3){ side, y, top - 0.04f }, (Vec3){ side, y, grip }, 0.022f, FACE_WOOD);
    }
    add_beam(site, (Vec3){ x - wide, y, grip }, (Vec3){ x + wide, y, grip }, 0.022f, FACE_WOOD);
}

static void add_bench(Site3 *site) {
    const Vec2 half = site->plot.half_m;
    const float up = ground_at(site, 0, 0) + 0.42f;
    add_box(site, (Vec3){ -half.x, -half.y, up - 0.06f }, (Vec3){ half.x, half.y, up },
            FACE_BOARDS);
    for (int32_t i = 0; i < 4; i++) {
        const float x = (i & 1 ? 1.0f : -1.0f) * (half.x - 0.14f);
        const float y = (i & 2 ? 1.0f : -1.0f) * (half.y - 0.05f);
        add_beam(site, (Vec3){ x, y, up - 0.05f }, (Vec3){ x, y, ground_at(site, x, y) - 0.1f },
                 0.035f, FACE_WOOD);
    }
}

/* two high wheels, a flat bed with bundles of straw on it, and the shafts down on the ground */
static void add_cart(Site3 *site) {
    const Vec2 half = site->plot.half_m;
    const float bed = CART_WHEEL_M + 0.10f, wide = half.y - 0.10f, end = -half.x - 0.42f;
    add_box(site, (Vec3){ -half.x + 0.45f, -wide, bed - 0.06f }, (Vec3){ half.x, wide, bed },
            FACE_BOARDS);
    for (int32_t s = -1; s <= 1; s += 2) {
        const float y = (float)s * wide;
        add_beam(site, (Vec3){ half.x, y, bed - 0.05f }, (Vec3){ end - 0.08f, y, 0.10f }, 0.04f,
                 FACE_WOOD);
        add_wheel(site, 0.45f, (float)s * (half.y + 0.02f));
    }
    add_beam(site, (Vec3){ end, -wide, 0.13f }, (Vec3){ end, wide, 0.13f }, 0.03f, FACE_WOOD);
    static const Vec2 BUNDLES[3] = { { -0.16f, 0.17f }, { 0.16f, 0.17f }, { 0, 0.44f } };
    for (int32_t i = 0; i < 3; i++) {
        const float y = BUNDLES[i].x, z = bed + BUNDLES[i].y;
        add_pole(site, (Vec3){ 0.05f, y, z }, (Vec3){ 1.15f, y, z }, (Vec2){ 0.18f, 0.16f },
                 FACE_THATCH_END);
    }
}

/* a rim of pieces and four spokes from the hub */
static void add_wheel(Site3 *site, float x, float y) {
    enum { PIECES = 12 };
    const float r = CART_WHEEL_M - 0.045f;
    for (int32_t i = 0; i < PIECES; i++) {
        const float a = TAU_F * (float)i / PIECES, b = TAU_F * (float)(i + 1) / PIECES;
        const Vec3 from = { x + r * cosf(a), y, CART_WHEEL_M + r * sinf(a) };
        add_beam(site, from, (Vec3){ x + r * cosf(b), y, CART_WHEEL_M + r * sinf(b) }, 0.045f,
                 FACE_WOOD);
        if (i % 3 == 0) {
            add_beam(site, from, (Vec3){ x, y, CART_WHEEL_M }, 0.028f, FACE_WOOD);
        }
    }
}

/* two posts that lean in, a tie through them, and two beams over all, the upper one bent up */
static void add_torii(Site3 *site) {
    const float half = site->plot.half_m.x, lean = 0.10f;
    for (int32_t s = -1; s <= 1; s += 2) {
        const float x = (float)s * half, ground = ground_at(site, x, 0);
        const float top = (float)s * (half - lean);
        add_pole(site, (Vec3){ x, 0, ground - 0.3f }, (Vec3){ top, 0, TORII_UP_M - 0.3f },
                 (Vec2){ TORII_POST_M, TORII_POST_M * 0.88f }, FACE_RED);
        add_pole(site, (Vec3){ x, 0, ground - 0.3f }, (Vec3){ x, 0, ground + 0.42f },
                 (Vec2){ TORII_POST_M + 0.07f, TORII_POST_M + 0.05f }, FACE_STONE);
    }
    const float tie = TORII_UP_M - 0.98f;
    add_box(site, (Vec3){ -half - 0.42f, -0.07f, tie }, (Vec3){ half + 0.42f, 0.07f, tie + 0.24f },
            FACE_RED);
    add_box(site, (Vec3){ -0.13f, -0.06f, tie + 0.24f }, (Vec3){ 0.13f, 0.06f, TORII_UP_M - 0.32f },
            FACE_WOOD);
    enum { PARTS = 8 };
    const float wide = half + 0.72f;
    for (int32_t i = 0; i < PARTS; i++) {
        const float u = 2 * (float)i / PARTS - 1, v = 2 * (float)(i + 1) / PARTS - 1;
        const float up = 0.26f * u * u * fabsf(u), next = 0.26f * v * v * fabsf(v);
        const Vec3 a = { u * wide, 0, TORII_UP_M + up }, b = { v * wide, 0, TORII_UP_M + next };
        const Vec3 down = { 0, 0, -0.21f }, over = { 0, 0, 0.16f };
        add_beam(site, vec3_add(a, down), vec3_add(b, down), 0.115f, FACE_RED);
        add_beam(site, vec3_add(a, over), vec3_add(b, over), 0.165f, FACE_WOOD);
        add_beam(site, a, b, 0.14f, FACE_RED);
    }
    add_paper_rope(site, half - 0.12f, tie - 0.10f);
    for (int32_t s = -1; s <= 1; s += 2) {
        add_paper_lantern(site, (Vec3){ (float)s * (half - 0.45f), 0, tie });
    }
}

/* a rope of straw from post to post, and paper folded in zigzag on it: the mark of a holy place */
static void add_paper_rope(Site3 *site, float half_m, float up_m) {
    enum { PARTS = 14 };
    const float y = -0.20f;
    for (int32_t i = 0; i < PARTS; i++) {
        const float u = 2 * (float)i / PARTS - 1, v = 2 * (float)(i + 1) / PARTS - 1;
        const Vec3 a = { u * half_m, y, up_m - 0.24f * (1 - u * u) };
        const Vec3 b = { v * half_m, y, up_m - 0.24f * (1 - v * v) };
        add_beam(site, a, b, 0.045f, FACE_BUNDLE);
        if (i % 4 == 2) {
            const Vec3 at = { b.x, y - 0.05f, b.z - 0.05f };
            for (int32_t fold = 0; fold < 2; fold++) {
                const float x = at.x + 0.05f * (float)fold, z = at.z - 0.19f * (float)fold;
                add_face(site,
                         (Vec3[4]){ { x - 0.07f, at.y, z },
                                    { x + 0.07f, at.y, z },
                                    { x - 0.07f, at.y, z - 0.2f },
                                    { x + 0.07f, at.y, z - 0.2f } },
                         FACE_WHITE);
            }
        }
    }
}

static void add_lantern_post(Site3 *site) {
    const float half = VILLAGE_POST_HALF_M, arm_m = 0.50f, arm_up_m = VILLAGE_POST_UP_M - 0.12f;
    add_box(site, (Vec3){ -half, -half, -0.2f }, (Vec3){ half, half, VILLAGE_POST_UP_M },
            FACE_WOOD);
    add_box(site, (Vec3){ -0.12f, -0.03f, arm_up_m }, (Vec3){ arm_m + 0.08f, 0.03f, arm_up_m + 0.07f },
            FACE_WOOD);
    add_paper_lantern(site, (Vec3){ arm_m, 0, arm_up_m });
}

/* four sheets of paper between two boards, on a cord: over the heads of all who go through */
static void add_paper_lantern(Site3 *site, Vec3 hook) {
    const float half = 0.17f, top = hook.z - 0.14f, low = top - 0.48f, board = half + 0.03f;
    add_beam(site, hook, (Vec3){ hook.x, hook.y, top }, 0.012f, FACE_WOOD);
    add_box(site, (Vec3){ hook.x - board, hook.y - board, top - 0.05f },
            (Vec3){ hook.x + board, hook.y + board, top }, FACE_WOOD);
    add_box(site, (Vec3){ hook.x - board, hook.y - board, low - 0.05f },
            (Vec3){ hook.x + board, hook.y + board, low }, FACE_WOOD);
    for (int32_t side = 0; side < 4; side++) {
        const Vec2 out = vec2_rot((Vec2){ half, 0 }, 0.5f * PI_F * (float)side);
        const Vec2 to_right = { -out.y, out.x };
        const Vec2 left = { hook.x + out.x - to_right.x, hook.y + out.y - to_right.y };
        const Vec2 right = { hook.x + out.x + to_right.x, hook.y + out.y + to_right.y };
        add_face_lit(site,
                     (Vec3[4]){ { left.x, left.y, top - 0.05f },
                                { right.x, right.y, top - 0.05f },
                                { left.x, left.y, low },
                                { right.x, right.y, low } },
                     FACE_LANTERN, 1);
    }
    if (site->look->lamp_count < VILLAGE_LAMPS_MAX) {
        const Vec2 at = vec2_sub(plot_to_world(&site->plot, (Vec2){ hook.x, hook.y }),
                                 (Vec2){ site->look->at.x, site->look->at.y });
        const float up_m = 0.5f * (top + low) + site->base_m - site->look->at.z;
        site->look->lamps[site->look->lamp_count++] = (Vec4){ at.x, at.y, up_m, 1.2f };
    }
}
