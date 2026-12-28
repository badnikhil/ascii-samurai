/* village_props: the small still things of the village. A new one is a function for its shape and a
 * row of VILLAGE_PROPS, both here: from the row it is placed, drawn, made solid and kept free of
 * trees. What a row can say stands at VillageProp in village.h. */
#include <math.h>

#include "village_faces.h"

#define BUCKET_HALF_M 0.17f
#define BUCKET_TALL_M 0.30f
#define STAVE_THICK_M 0.015f
#define CART_WHEEL_M 0.52f
#define FENCE_UP_M 1.05f
#define CANE_M 0.21f       /* from one cane of a fence to the next */
#define POST_DEEP_M 0.35f  /* so far a post goes into the ground */
#define TARGET_HALF_M 0.55f
#define TRUNK_HALF_M 0.21f
#define TRUNK_HALF_LONG_M 2.1f
#define CEDAR_KG_PER_M3 380.0f /* dry, as all wood here */
#define ZELKOVA_KG_PER_M3 690.0f /* the wood of wheels */
/* 2 pi r wide, as thick as a stave, of the area pi r^2 */
#define BUCKET_TIMBER { 2 * STAVE_THICK_M / BUCKET_HALF_M, CEDAR_KG_PER_M3, STAVE_THICK_M }

static void add_bucket(Site3 *site);
static void add_bench(Site3 *site);
static void add_cart(Site3 *site);
static void add_wheel(Site3 *site, float x, float y);
static void add_signboard(Site3 *site);
static void add_fence_panel(Site3 *site);
static void add_lantern_post(Site3 *site);
static void add_straw_target(Site3 *site);
static void add_trunk(Site3 *site);

const VillageProp VILLAGE_PROPS[] = {
    { .name = "left bucket",
      .add_faces = add_bucket,
      .half_m = { BUCKET_HALF_M, BUCKET_HALF_M },
      .tall_m = BUCKET_TALL_M,
      .place = BY_THE_WELL,
      .at_m = { -1.07f, -0.77f },
      .timber = BUCKET_TIMBER },
    { .name = "right bucket",
      .add_faces = add_bucket,
      .half_m = { BUCKET_HALF_M, BUCKET_HALF_M },
      .tall_m = BUCKET_TALL_M,
      .place = BY_THE_WELL,
      .at_m = { -0.72f, -1.12f },
      .timber = BUCKET_TIMBER },
    { .name = "bench",
      .add_faces = add_bench,
      .half_m = { 0.85f, 0.19f },
      .tall_m = 0.44f,
      .place = NEAR_THE_WELL,
      .free_m = 1.0f,
      .is_seat = true,
      .timber = { 0.14f, CEDAR_KG_PER_M3, 0.06f } }, /* the board is 6 of the 44 cm */
    { .name = "cart",
      .add_faces = add_cart,
      .half_m = { 1.25f, 0.48f },
      .tall_m = 0.85f,
      .place = ON_THE_SQUARE,
      .turn_rad = 0.25f,
      /* upright through the bed: 460 cm^2 of it, 130 of the shafts, 330 of the rims, of 0.82 m^2;
       * half of that is zelkova */
      .timber = { 0.11f, 0.5f * (CEDAR_KG_PER_M3 + ZELKOVA_KG_PER_M3), 0.05f } },
    { .name = "signboard",
      .add_faces = add_signboard,
      .half_m = { 0.62f, 0.06f },
      .tall_m = 1.75f,
      .place = BY_THE_GATE,
      .at_m = { -1.7f, -1.9f },
      .turn_rad = 0.35f,
      .timber = { 0.33f, CEDAR_KG_PER_M3, 0.04f } }, /* the board is 4 of the 12 cm */
};
const int32_t VILLAGE_PROP_COUNT = sizeof VILLAGE_PROPS / sizeof VILLAGE_PROPS[0];
_Static_assert(sizeof VILLAGE_PROPS / sizeof VILLAGE_PROPS[0] <= VILLAGE_PROPS_MAX,
               "more props than Village has room for: raise VILLAGE_PROPS_MAX");

const VillageProp VILLAGE_FENCE_PANEL = {
    .name = "fence",
    .add_faces = add_fence_panel,
    .half_m = { 0.5f, 0.10f }, /* or a little shorter, for whole panels in a fence */
    .tall_m = 1.25f,
    /* level, of 0.2 m^2: a post of 80 cm^2, and five canes of 27 cm^2 that are hollow, 0.36 of a
     * full one as in SURFACE_BAMBOO. Most of the way of a cut goes through their thin walls. */
    .timber = { 0.065f, CEDAR_KG_PER_M3, 0.01f },
};
const VillageProp VILLAGE_LANTERN_POST = {
    .name = "lantern post",
    .add_faces = add_lantern_post,
    .half_m = { VILLAGE_POST_HALF_M, VILLAGE_POST_HALF_M },
    .tall_m = VILLAGE_POST_UP_M,
    .timber = { 1, CEDAR_KG_PER_M3, 2 * VILLAGE_POST_HALF_M },
};

const VillageProp VILLAGE_STRAW_TARGET = {
    .name = "straw target",
    .add_faces = add_straw_target,
    .half_m = { TARGET_HALF_M, 0.09f },
    .tall_m = VILLAGE_TARGET_UP_M + TARGET_HALF_M,
    .timber = { 0.10f, CEDAR_KG_PER_M3, 0.05f }, /* its two legs; the straw is nearly free */
};

const VillageProp VILLAGE_TRUNK = {
    .name = "trunk",
    .add_faces = add_trunk,
    .half_m = { TRUNK_HALF_LONG_M, TRUNK_HALF_M },
    .tall_m = 2 * TRUNK_HALF_M,
    .timber = { 0.79f, CEDAR_KG_PER_M3, 2 * TRUNK_HALF_M }, /* round in its box */
};

/* staves round a bottom, a hoop, water in it, and a handle over it */
static void add_bucket(Site3 *site) {
    const float wide = BUCKET_HALF_M, top = BUCKET_TALL_M;
    enum { STAVES = 8 };
    for (int32_t i = 0; i < STAVES; i++) {
        const float a = TAU_F * (float)i / STAVES, b = TAU_F * (float)(i + 1) / STAVES;
        const Vec2 from = { wide * cosf(a), wide * sinf(a) };
        const Vec2 to = { wide * cosf(b), wide * sinf(b) };
        const float foot = 0.84f; /* narrower there */
        add_board(site,
                  (Vec3[4]){ { from.x, from.y, top },
                             { to.x, to.y, top },
                             { foot * from.x, foot * from.y, -0.05f },
                             { foot * to.x, foot * to.y, -0.05f } },
                  STAVE_THICK_M, FACE_BOARDS);
    }
    const float floor = 0.105f, up = 0.01f;
    add_board(site,
              (Vec3[4]){ { -floor, floor, up },
                         { floor, floor, up },
                         { -floor, -floor, up },
                         { floor, -floor, up } },
              STAVE_THICK_M, FACE_BOARDS);
    add_pole(site, (Vec3){ 0, 0, 0.19f }, (Vec3){ 0, 0, 0.24f },
             (Vec2){ wide * 1.03f, wide * 1.05f }, FACE_CANE);
    const float in = 0.66f * wide, water = top - 0.03f, grip = top + 0.15f;
    add_face(site,
             (Vec3[4]){ { -in, in, water },
                        { in, in, water },
                        { -in, -in, water },
                        { in, -in, water } },
             FACE_DARK);
    for (int32_t s = -1; s <= 1; s += 2) {
        const float side = (float)s * wide;
        add_beam(site, (Vec3){ side, 0, top - 0.04f }, (Vec3){ side, 0, grip }, 0.022f, FACE_WOOD);
    }
    add_beam(site, (Vec3){ -wide, 0, grip }, (Vec3){ wide, 0, grip }, 0.022f, FACE_WOOD);
}

/* a board on four legs, each down to the ground where it stands */
static void add_bench(Site3 *site) {
    const Vec2 half = site->plot.half_m;
    const float up = 0.42f; /* solid up to 2 cm over it, see its row */
    add_board(site,
              (Vec3[4]){ { -half.x, half.y, up },
                         { half.x, half.y, up },
                         { -half.x, -half.y, up },
                         { half.x, -half.y, up } },
              0.06f, FACE_BOARDS);
    for (int32_t i = 0; i < 4; i++) {
        const float x = (i & 1 ? 1.0f : -1.0f) * (half.x - 0.14f);
        const float y = (i & 2 ? 1.0f : -1.0f) * (half.y - 0.05f);
        add_beam(site, (Vec3){ x, y, up - 0.05f }, (Vec3){ x, y, ground_at(site, x, y) - 0.01f },
                 0.035f, FACE_WOOD);
    }
}

/* two high wheels on an axle, a flat bed with bundles of straw on it, and the shafts down on the
 * ground */
static void add_cart(Site3 *site) {
    const Vec2 half = site->plot.half_m;
    const float bed = CART_WHEEL_M + 0.10f, wide = half.y - 0.10f, end = -half.x - 0.42f;
    add_board(site,
              (Vec3[4]){ { -half.x + 0.45f, wide, bed },
                         { half.x, wide, bed },
                         { -half.x + 0.45f, -wide, bed },
                         { half.x, -wide, bed } },
              0.06f, FACE_BOARDS);
    add_beam(site, (Vec3){ 0.45f, -half.y - 0.02f, CART_WHEEL_M },
             (Vec3){ 0.45f, half.y + 0.02f, CART_WHEEL_M }, 0.04f, FACE_WOOD);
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
        add_round_beam(site, (Vec3){ 0.05f, y, z }, (Vec3){ 1.15f, y, z },
                       (Vec2){ 0.18f, 0.16f }, FACE_THATCH_END);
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

/* two posts, a board with a sheet of paper on its front, and a small roof against the rain */
static void add_signboard(Site3 *site) {
    const float half = 0.55f, low = 0.75f, top = 1.45f, ridge = 1.80f, eave = 1.55f, out = 0.26f;
    for (int32_t s = -1; s <= 1; s += 2) {
        const float x = (float)s * half;
        add_beam(site, (Vec3){ x, 0, ground_at(site, x, 0) - 0.3f }, (Vec3){ x, 0, ridge }, 0.045f,
                 FACE_WOOD);
        const float left = (float)s * (half + 0.15f); /* as seen from that side */
        add_board(site,
                  (Vec3[4]){ { left, 0, ridge },
                             { -left, 0, ridge },
                             { left, (float)s * out, eave },
                             { -left, (float)s * out, eave } },
                  0.02f, FACE_BOARDS);
    }
    add_board(site,
              (Vec3[4]){ { -half, -0.02f, top },
                         { half, -0.02f, top },
                         { -half, -0.02f, low },
                         { half, -0.02f, low } },
              0.04f, FACE_BOARDS);
    /* paper with the crest of the village, hung head down: upright its three leaves make a skull */
    const float left = -0.32f, right = 0.32f, front = -0.04f;
    const float foot = low + 0.06f, head = top - 0.06f;
    add_face(site,
             (Vec3[4]){ { right, front, foot },
                        { left, front, foot },
                        { right, front, head },
                        { left, front, head } },
             FACE_LANTERN);
}

/* a post in the middle, two rails, and canes tied to them */
static void add_fence_panel(Site3 *site) {
    const float half = site->plot.half_m.x;
    const float left = ground_at(site, -half, 0), right = ground_at(site, half, 0);
    add_round_beam(site, (Vec3){ 0, 0, -POST_DEEP_M }, (Vec3){ 0, 0, FENCE_UP_M + 0.08f },
                   (Vec2){ 0.055f, 0.045f }, FACE_WOOD);
    static const float RAILS_UP_M[2] = { 0.32f, 0.82f };
    for (int32_t i = 0; i < 2; i++) {
        add_beam(site, (Vec3){ -half, -0.045f, left + RAILS_UP_M[i] },
                 (Vec3){ half, -0.045f, right + RAILS_UP_M[i] }, 0.028f, FACE_CANE);
    }
    const int32_t canes = (int32_t)roundf(2 * half / CANE_M);
    for (int32_t i = 0; i < canes; i++) {
        const float x = lerpf(-half, half, ((float)i + 0.5f) / (float)canes) + 0.03f * any_of(site);
        const float ground = ground_at(site, x, 0), y = 0.03f;
        const float up = FENCE_UP_M * (0.90f + 0.14f * any_of(site));
        add_beam(site, (Vec3){ x, y, ground - 0.05f }, (Vec3){ x, y, ground + up }, 0.026f,
                 FACE_CANE);
    }
}

/* the arm goes out along x */
static void add_lantern_post(Site3 *site) {
    const float arm_up = VILLAGE_POST_HOOK_M + 0.035f;
    add_beam(site, (Vec3){ 0, 0, -POST_DEEP_M }, (Vec3){ 0, 0, VILLAGE_POST_UP_M },
             VILLAGE_POST_HALF_M, FACE_WOOD);
    add_beam(site, (Vec3){ -0.12f, 0, arm_up }, (Vec3){ VILLAGE_POST_ARM_M + 0.08f, 0, arm_up },
             0.035f, FACE_WOOD);
    add_paper_lantern(site, (Vec3){ VILLAGE_POST_ARM_M, 0, arm_up - 0.035f });
}

/* bound straw on two legs, and on its front a sheet of paper with rings */
static void add_straw_target(Site3 *site) {
    const float half = TARGET_HALF_M, middle = VILLAGE_TARGET_UP_M, front = -site->plot.half_m.y;
    const Vec3 straw[4] = { { -half, front, middle + half },
                            { half, front, middle + half },
                            { -half, front, middle - half },
                            { half, front, middle - half } };
    add_board(site, straw, 2 * site->plot.half_m.y, FACE_THATCH_END);
    for (int32_t s = -1; s <= 1; s += 2) {
        const float x = (float)s * (half - 0.08f), foot = ground_at(site, x, 0.06f);
        add_beam(site, (Vec3){ x, 0.12f, foot - POST_DEEP_M },
                 (Vec3){ x, 0.12f, middle + half + 0.06f },
                 0.035f, FACE_WOOD);
    }
    Vec3 paper[4];
    for (int32_t i = 0; i < 4; i++) {
        const float up_m = 0.90f * (straw[i].z - middle);
        paper[i] = (Vec3){ 0.90f * straw[i].x, front - 0.012f, middle + up_m };
    }
    add_face(site, paper, FACE_RINGS);
}

/* a felled one on the ground, sawn at both ends, with the stubs of boughs */
static void add_trunk(Site3 *site) {
    const float half = TRUNK_HALF_LONG_M, thick = TRUNK_HALF_M, low = 0.02f;
    add_round_beam(site, (Vec3){ -half, 0, ground_at(site, -half, 0) + thick - low },
                   (Vec3){ half, 0, ground_at(site, half, 0) + thick - low },
                   (Vec2){ thick, 0.86f * thick }, FACE_WOOD);
    for (int32_t s = -1; s <= 1; s += 2) { /* the pale wood of each end */
        const float side = (float)s, x = side * (half + 0.006f), up = ground_at(site, side * half, 0) + thick - low;
        const float in = 0.66f * (s < 0 ? thick : 0.86f * thick);
        add_face(site,
                 (Vec3[4]){ { x, -side * in, up + in }, { x, side * in, up + in },
                            { x, -side * in, up - in }, { x, side * in, up - in } },
                 FACE_FRESH);
    }
    static const float STUBS_X[] = { -1.3f, -0.45f, 0.75f, 1.35f };
    for (int32_t i = 0; i < (int32_t)(sizeof STUBS_X / sizeof STUBS_X[0]); i++) {
        const float x = STUBS_X[i], side = i % 2 ? 1.0f : -1.0f, up = ground_at(site, x, 0) + thick;
        add_round_beam(site, (Vec3){ x, 0.3f * side * thick, up },
                       (Vec3){ x + 0.16f, 1.5f * side * thick, up + 0.24f }, (Vec2){ 0.045f, 0.03f },
                       FACE_WOOD);
    }
}
