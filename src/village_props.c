/* village_props: the small still things of the village. A new one is a function for its shape and a
 * row of VILLAGE_PROPS, both here: from the row it is placed, drawn, made solid and kept free of
 * trees. What a row can say stands at VillageProp in village.h. */
#include <math.h>

#include "village_faces.h"

#define BUCKET_HALF_M 0.17f
#define BUCKET_TALL_M 0.30f
#define CART_WHEEL_M 0.52f

static void add_bucket(Site3 *site);
static void add_bench(Site3 *site);
static void add_cart(Site3 *site);
static void add_wheel(Site3 *site, float x, float y);
static void add_signboard(Site3 *site);

const VillageProp VILLAGE_PROPS[] = {
    { .name = "left bucket",
      .add_faces = add_bucket,
      .half_m = { BUCKET_HALF_M, BUCKET_HALF_M },
      .tall_m = BUCKET_TALL_M,
      .place = BY_THE_WELL,
      .at_m = { -1.07f, -0.77f } },
    { .name = "right bucket",
      .add_faces = add_bucket,
      .half_m = { BUCKET_HALF_M, BUCKET_HALF_M },
      .tall_m = BUCKET_TALL_M,
      .place = BY_THE_WELL,
      .at_m = { -0.72f, -1.12f } },
    { .name = "bench",
      .add_faces = add_bench,
      .half_m = { 0.85f, 0.19f },
      .tall_m = 0.44f,
      .place = NEAR_THE_WELL,
      .free_m = 1.0f,
      .is_seat = true,
      .wood = 0.14f },
    { .name = "cart",
      .add_faces = add_cart,
      .half_m = { 1.25f, 0.48f },
      .tall_m = 0.85f,
      .place = ON_THE_SQUARE,
      .turn_rad = 0.25f },
    { .name = "signboard",
      .add_faces = add_signboard,
      .half_m = { 0.62f, 0.06f },
      .tall_m = 1.75f,
      .place = BY_THE_GATE,
      .at_m = { -1.7f, -1.9f },
      .turn_rad = 0.35f,
      .wood = 0.33f },
};
const int32_t VILLAGE_PROP_COUNT = sizeof VILLAGE_PROPS / sizeof VILLAGE_PROPS[0];
_Static_assert(sizeof VILLAGE_PROPS / sizeof VILLAGE_PROPS[0] <= VILLAGE_PROPS_MAX,
               "more props than Village has room for: raise VILLAGE_PROPS_MAX");

/* staves, a hoop, water in it, and a handle over it */
static void add_bucket(Site3 *site) {
    const float wide = BUCKET_HALF_M, top = BUCKET_TALL_M;
    add_pole(site, (Vec3){ 0, 0, -0.05f }, (Vec3){ 0, 0, top },
             (Vec2){ wide * 0.84f, wide }, FACE_BOARDS);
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
