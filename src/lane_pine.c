#include "lane_pine.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "look_set.h"

#define ROUND 16
#define CLOUDS 9
#define TRUNK_ROWS 7
#define BOUGH_ROWS 3
#define SIGN_TALL_M 0.074f  /* 10 pixels from the usual distance */
#define SIGN_TURN_RAD 0.24f /* no letter is turned further than this */
#define SLANT_RAD 0.43f     /* of a / in the font */
#define FILL_TALL 0.66f     /* of the letters inside a cloud against those of the sprays */
#define CLOUD_DEEP 0.62f    /* its measure away from the eye against its breadth */
#define DARK_HALF_M 0.14f   /* the ragged dark behind a spray */
#define BARK_BEFORE_M 0.08f /* the bark, before its wood: boughs begin inside the trunk */
/* of the plan of what is taken: as fine as a stroke, or two cross unseen */
#define PICTURE_CELL_M 0.005f
#define PICTURE_CELLS 1000
#define MIDDLE_UP_M 2.2f /* of the tree: there is the middle of the plan */
#define SPRAY_ROWS 8     /* of a cloud, to each side of its middle */
#define SPRAY_COLS 10
#define SPOTS_MAX ((2 * SPRAY_ROWS + 1) * (2 * SPRAY_COLS + 1))
#define TAKEN INT16_MAX
#define NOTHING INT16_MIN

typedef struct {
    SolidMesh *mesh;
    Vec3 foot, eye, right, up;
    /* The picture that the camera has of the tree: how near to it the wood is, in millimetres, or
     * TAKEN by a letter or by a cloud before the ones to come. */
    int16_t (*nearest)[PICTURE_CELLS];
} Pine;

typedef struct { /* a stroke of ink in the picture: its middle, half its length, its half breadth */
    Vec2 at, half_way;
    float thick;
} Ink;

typedef struct {
    char letter;
    float turn_rad, tall_m, light;
    Vec3 pos, normal;
    uint32_t seed;
    uint8_t stuff;
} Sign;

typedef struct {
    Vec3 middle;
    Vec2 half_m;
    uint32_t seed;
} Cloud;

typedef struct {
    Vec3 on, normal;
    float leaning, light;
    uint32_t seed;
} CloudSpot;

static void add_wood(Pine *pine, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed);
static void take_wood(Pine *pine, Vec3 from, Vec3 to, float thick);
static void add_bark(Pine *pine, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed);
static void add_bark_row(Pine *pine, Vec3 middle, Vec3 way, float thick, uint32_t seed);
static void add_cushion(Pine *pine, const Cloud *cloud);
static void add_cloud(Pine *pine, const Cloud *cloud);
static int32_t cloud_spots(const Pine *pine, const Cloud *cloud, CloudSpot *out_spots);
static bool cloud_spot(const Pine *pine, const Cloud *cloud, Vec2 at_m, float reach,
                       CloudSpot *out_spot);
static void add_spray(Pine *pine, const CloudSpot *spot, uint32_t seed);
static void add_needle(Pine *pine, Sign *sign, float turn);
static void add_dark(Pine *pine, const CloudSpot *spot, uint32_t seed);
static void add_sign(Pine *pine, const Sign *sign);
static void put_letter(Pine *pine, const Sign *sign, float half_wide_m);
static Ink ink_of(const Pine *pine, const Sign *sign);
static bool is_free(const Pine *pine, const Ink *ink, float near_m);
static void take(Pine *pine, const Ink *ink, float near_m, int16_t mark);
static bool covers(const Ink *ink, int32_t ix, int32_t iy);
static void cells_of(const Ink *ink, int32_t out_low[2], int32_t out_high[2]);
static Vec2 in_picture(const Pine *pine, Vec3 pos);
static float nearness(const Pine *pine, Vec3 pos);

/* A trunk that leans and turns back, and clouds of needles on its boughs. The nearest cloud takes
 * its place in the picture first; what stands behind goes where there is still room for a whole
 * letter. */
void pine_grow(SolidMesh *mesh, Vec3 foot_m) {
    static const Vec3 TRUNK[TRUNK_ROWS] = { { 0.45f, 0.15f, 3.45f },  { 0.10f, 0.10f, 2.75f },
                                            { -0.45f, 0.05f, 2.05f }, { -0.50f, 0.0f, 1.45f },
                                            { -0.10f, 0.0f, 0.80f },  { 0.05f, 0.0f, 0.35f },
                                            { 0, 0, -0.05f } };
    static const float THICK_M[TRUNK_ROWS] = { 0.04f, 0.075f, 0.10f, 0.12f, 0.14f, 0.17f, 0.25f };
    static const float BOUGH_M[BOUGH_ROWS] = { 0.02f, 0.035f, 0.05f };
    static const struct {
        Vec3 at;
        Vec2 half_m;
        int32_t from; /* the place on the trunk where its bough begins */
    } PADS[CLOUDS] = {
        /* from the nearest to the eye to the farthest */
        { { 0.50f, 0.15f, 3.60f }, { 0.75f, 0.30f }, 0 },
        { { -1.25f, -0.10f, 2.45f }, { 0.85f, 0.26f }, 2 },
        { { -1.15f, -0.95f, 1.75f }, { 0.65f, 0.20f }, 3 },
        { { -0.35f, 0.40f, 3.15f }, { 0.70f, 0.24f }, 1 },
        { { 0.55f, -0.65f, 2.40f }, { 0.70f, 0.22f }, 2 },
        { { 1.15f, -0.15f, 2.95f }, { 0.75f, 0.24f }, 1 },
        { { -1.55f, 0.65f, 1.95f }, { 0.65f, 0.20f }, 3 },
        { { 0.75f, 0.85f, 2.55f }, { 0.75f, 0.22f }, 1 },
        { { 1.35f, 0.25f, 1.95f }, { 0.60f, 0.18f }, 2 },
    };
    Pine pine = { .mesh = mesh, .foot = foot_m };
    pine.eye = look_to_eye();
    pine.right = look_picture_right();
    pine.up = vec3_cross(pine.eye, pine.right);
    pine.nearest = malloc(PICTURE_CELLS * sizeof *pine.nearest);
    if (!pine.nearest) {
        mesh->left_out++;
        return;
    }
    for (int32_t i = 0; i < PICTURE_CELLS * PICTURE_CELLS; i++) {
        pine.nearest[i / PICTURE_CELLS][i % PICTURE_CELLS] = NOTHING;
    }
    Vec3 trunk[TRUNK_ROWS], boughs[CLOUDS][BOUGH_ROWS];
    for (int32_t i = 0; i < TRUNK_ROWS; i++) {
        trunk[i] = vec3_add(foot_m, TRUNK[i]);
    }
    add_wood(&pine, trunk, THICK_M, TRUNK_ROWS, 700);
    for (int32_t i = 0; i < CLOUDS; i++) {
        const Vec3 pad = vec3_add(foot_m, PADS[i].at), root = trunk[PADS[i].from];
        boughs[i][0] = pad;
        boughs[i][1] = vec3_add(vec3_lerp(pad, root, 0.5f), (Vec3){ 0, 0, -0.1f });
        boughs[i][2] = root;
        add_wood(&pine, boughs[i], BOUGH_M, BOUGH_ROWS, 720 + (uint32_t)i);
    }
    /* letters hide by their order: the bark, the dark behind the needles, the needles */
    add_bark(&pine, trunk, THICK_M, TRUNK_ROWS, 700);
    for (int32_t i = 0; i < CLOUDS; i++) {
        add_bark(&pine, boughs[i], BOUGH_M, BOUGH_ROWS, 720 + (uint32_t)i);
    }
    for (int32_t i = 0; i < CLOUDS; i++) {
        const Cloud cloud = { boughs[i][0], PADS[i].half_m, 710 + (uint32_t)i };
        add_cushion(&pine, &cloud);
        CloudSpot spots[SPOTS_MAX];
        const int32_t count = cloud_spots(&pine, &cloud, spots);
        for (int32_t k = 0; k < count; k++) {
            add_dark(&pine, &spots[k], spots[k].seed);
        }
    }
    for (int32_t i = 0; i < CLOUDS; i++) {
        const Cloud cloud = { boughs[i][0], PADS[i].half_m, 710 + (uint32_t)i };
        add_cloud(&pine, &cloud);
    }
    free(pine.nearest);
}

/* the dark round of the wood; along: from its thin end to its thick one */
static void add_wood(Pine *pine, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed) {
    enum { COLS = 10 };
    MeshRing rings[MESH_RINGS_MAX];
    Vec3 points[MESH_RINGS_MAX * COLS];
    for (int32_t i = 0; i < rows; i++) {
        const Vec3 way =
            vec3_norm(vec3_sub(along[i > 0 ? i - 1 : 0], along[i + 1 < rows ? i + 1 : i]));
        const Vec3 east = vec3_norm(vec3_cross((Vec3){ 0, 1, 0 }, way));
        rings[i] = (MeshRing){ along[i], vec3_scale(east, thick_m[i]),
                               vec3_scale(vec3_cross(way, east), thick_m[i]) };
        if (i > 0) {
            take_wood(pine, along[i - 1], along[i], thick_m[i - 1]);
        }
    }
    mesh_net_round(rings, rows, COLS, points);
    const MeshNet net = { points, COLS, rows, true, THING_BARK, MESH_KEPT + seed };
    mesh_add_net(pine->mesh, &net);
}

/* in short pieces: wood that leans is not everywhere as near */
static void take_wood(Pine *pine, Vec3 from, Vec3 to, float thick) {
    enum { PIECES = 12 };
    const Vec3 half_way = vec3_scale(vec3_sub(to, from), 0.5f / PIECES);
    for (int32_t i = 0; i < PIECES; i++) {
        const Vec3 at = vec3_lerp(from, to, ((float)i + 0.5f) / PIECES);
        const float near_m = nearness(pine, at);
        const Ink shape = { in_picture(pine, at),
                            { vec3_dot(half_way, pine->right), vec3_dot(half_way, pine->up) },
                            thick };
        take(pine, &shape, near_m, (int16_t)(1000 * near_m));
    }
}

/* Bark in rows across the wood, as the eye sees it: letters of one size that stand upright, and not
 * a net that is squeezed where the wood turns away. */
static void add_bark(Pine *pine, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed) {
    const float step_m = 0.92f * SIGN_TALL_M;
    float due_m = 0.5f * step_m; /* until the next row, as the eye measures it */
    uint32_t row = 0;
    for (int32_t i = 0; i + 1 < rows; i++) {
        const Vec3 way = vec3_sub(along[i + 1], along[i]);
        const float long_m =
            vec2_len((Vec2){ vec3_dot(way, pine->right), vec3_dot(way, pine->up) });
        for (; due_m < long_m; due_m += step_m, row++) {
            const float share = due_m / long_m;
            add_bark_row(pine, vec3_add(along[i], vec3_scale(way, share)), way,
                         lerpf(thick_m[i], thick_m[i + 1], share), hash_u32(seed + 64 * row));
        }
        due_m -= long_m;
    }
}

static void add_bark_row(Pine *pine, Vec3 middle, Vec3 way, float thick, uint32_t seed) {
    static const char LEFT[] = "({({", MIDDLE[] = "|/|)|(!\\", RIGHT[] = ")})}", FLAT[] = "-=~-";
    const float wide_m = 0.40f * SIGN_TALL_M;
    const Vec3 across = vec3_norm(vec3_cross(pine->eye, way));
    const float lean = atan2f(-vec3_dot(way, pine->right), -vec3_dot(way, pine->up));
    const bool is_flat = fabsf(lean) > 0.9f;
    /* a bough comes out of the dark only near the trunk, and not in even rows */
    const float gone = is_flat ? clampf((0.055f - thick) / 0.03f, 0, 1) : 0;
    if (hash_unit(0, 7, seed) < gone) {
        return;
    }
    const int32_t signs = 1 + (int32_t)(2 * thick / wide_m);
    for (int32_t k = 0; k < signs; k++) {
        const float off = ((float)k + 0.5f - 0.5f * (float)signs) * wide_m;
        const float out = sqrtf(fmaxf(thick * thick - off * off, 0));
        const uint32_t own = hash2_u32(1, k, seed);
        const Vec3 normal =
            vec3_norm(vec3_add(vec3_scale(across, off), vec3_scale(pine->eye, out)));
        const char round = signs < 3 ? 0 : k == 0 ? LEFT[own & 3] : RIGHT[own & 3];
        const bool is_edge = signs > 2 && (k == 0 || k == signs - 1);
        const Sign sign = {
            .letter = is_flat   ? FLAT[own & 3]
                      : is_edge ? round
                                : MIDDLE[own & 7],
            .turn_rad = is_flat ? 0 : clampf(lean, -SIGN_TURN_RAD, SIGN_TURN_RAD),
            .tall_m = SIGN_TALL_M,
            .light = is_flat ? 0.45f * (1 - gone) + 0.05f : 1.5f,
            .pos = vec3_add(vec3_add(middle, vec3_scale(normal, thick + 0.02f)),
                            vec3_scale(pine->eye, BARK_BEFORE_M)),
            .normal = normal,
            .seed = own,
            .stuff = THING_BARK,
        };
        put_letter(pine, &sign, 0.25f * sign.tall_m);
    }
}

/* the dark heart of a cloud, which throws its shadow */
static void add_cushion(Pine *pine, const Cloud *cloud) {
    enum { RINGS = 5 };
    static const Vec2 SHAPE[RINGS] = {
        { 0.02f, 0.7f }, { 0.38f, 0.5f }, { 0.56f, 0.1f }, { 0.36f, -0.1f }, { 0.02f, -0.2f }
    };
    const Vec3 ahead = { -pine->right.y, pine->right.x, 0 };
    MeshRing rings[RINGS];
    Vec3 points[RINGS * ROUND];
    for (int32_t i = 0; i < RINGS; i++) {
        const float wide = cloud->half_m.x * SHAPE[i].x;
        rings[i] =
            (MeshRing){ vec3_add(cloud->middle, (Vec3){ 0, 0, cloud->half_m.y * SHAPE[i].y }),
                        vec3_scale(pine->right, wide), vec3_scale(ahead, CLOUD_DEEP * wide) };
    }
    mesh_net_round(rings, RINGS, ROUND, points);
    const MeshNet net = { points, ROUND, RINGS, true, THING_NEEDLE, MESH_KEPT + cloud->seed };
    mesh_add_net(pine->mesh, &net);
}

/* where its sprays are: all over its upper side, and single ones at its edge */
static int32_t cloud_spots(const Pine *pine, const Cloud *cloud, CloudSpot *out_spots) {
    const Vec2 cell = { 1.80f * SIGN_TALL_M, 1.60f * SIGN_TALL_M };
    int32_t count = 0;
    for (int32_t iy = -SPRAY_ROWS; iy <= SPRAY_ROWS; iy++) {
        for (int32_t ix = -SPRAY_COLS; ix <= SPRAY_COLS; ix++) {
            const Vec2 loose = { hash_unit(ix, iy, cloud->seed + 40) - 0.5f,
                                 hash_unit(ix, iy, cloud->seed + 41) - 0.5f };
            const Vec2 at = { ((float)ix + 0.5f * (float)(iy & 1) + 0.5f * loose.x) * cell.x,
                              ((float)iy + 0.5f * loose.y) * cell.y };
            const float reach = 0.62f + 0.55f * hash_unit(ix, iy, cloud->seed + 42);
            if (cloud_spot(pine, cloud, at, reach, &out_spots[count])) {
                out_spots[count++].seed = hash2_u32(ix, iy, cloud->seed);
            }
        }
    }
    return count;
}

/* the sprays, and between them small dim needles, as many as there is room for */
static void add_cloud(Pine *pine, const Cloud *cloud) {
    enum { FILL_ROWS = 16, FILL_COLS = 26 };
    const Vec2 fill = { 0.034f, 0.042f };
    CloudSpot spots[SPOTS_MAX];
    const int32_t count = cloud_spots(pine, cloud, spots);
    for (int32_t i = 0; i < count; i++) {
        add_spray(pine, &spots[i], spots[i].seed);
    }
    for (int32_t iy = -FILL_ROWS; iy <= FILL_ROWS; iy++) {
        for (int32_t ix = -FILL_COLS; ix <= FILL_COLS; ix++) {
            const uint32_t own = hash2_u32(ix, iy, cloud->seed + 43);
            const Vec2 at = { ((float)ix + 0.5f * (float)(iy & 1)) * fill.x, (float)iy * fill.y };
            CloudSpot spot;
            if (cloud_spot(pine, cloud, at, 0.95f, &spot)) {
                Sign needle = { .tall_m = FILL_TALL * SIGN_TALL_M,
                                .light = 0.72f * spot.light,
                                .pos = spot.on,
                                .normal = spot.normal,
                                .seed = own,
                                .stuff = THING_NEEDLE };
                add_needle(pine, &needle, spot.leaning + 2.2f * (hash_unit(ix, iy, own) - 0.5f));
            }
        }
    }
    for (int32_t i = 0; i < count; i++) {
        const Ink all = { in_picture(pine, spots[i].on), { 0, 0 }, DARK_HALF_M };
        take(pine, &all, nearness(pine, spots[i].on), TAKEN);
    }
}

/* at_m: from its middle to the right and away from the eye. False: outside its edge, which is at
 * `reach` of its size there. */
static bool cloud_spot(const Pine *pine, const Cloud *cloud, Vec2 at_m, float reach,
                       CloudSpot *out_spot) {
    const Vec3 ahead = { -pine->right.y, pine->right.x, 0 };
    const float wide = cloud->half_m.x, deep = CLOUD_DEEP * wide, high = cloud->half_m.y;
    const Vec2 at = { at_m.x / wide, at_m.y / deep };
    const float out = vec2_len(at), up = sqrtf(fmaxf(1 - out * out, 0));
    if (out > reach) {
        return false;
    }
    const Vec3 on = vec3_add(vec3_scale(pine->right, at_m.x), vec3_scale(ahead, at_m.y));
    const Vec3 normal =
        vec3_add(vec3_scale(pine->right, at.x / wide), vec3_scale(ahead, at.y / deep));
    *out_spot = (CloudSpot){
        .on = vec3_add(cloud->middle, vec3_add(on, (Vec3){ 0, 0, up * high })),
        .normal = vec3_norm(vec3_add(normal, (Vec3){ 0, 0, (up + 0.2f) / high })),
        .leaning = 0.75f * at.x,
        /* bright behind and dark in front: so one shelf stands out before the next */
        .light = lerpf(0.55f, 1.7f, clampf(0.5f + 0.6f * at.y, 0, 1)),
    };
    return true;
}

/* The needles at the end of a twig: letters that point away from its bud, most of them upwards. */
static void add_spray(Pine *pine, const CloudSpot *spot, uint32_t seed) {
    static const struct {
        float turn_deg, out; /* from upright, clockwise; from the bud, in heights of a letter */
        float light, share;  /* how bright, and how often it is there */
    } NEEDLES[] = { { 0, 0.98f, 1.20f, 1 },      { -28, 0.97f, 1.05f, 1 },
                    { 28, 0.97f, 1.05f, 1 },     { -58, 1.04f, 0.95f, 0.9f },
                    { 58, 1.04f, 0.95f, 0.9f },  { -88, 0.55f, 0.75f, 0.9f },
                    { 88, 0.55f, 0.75f, 0.9f },  { -92, 1.02f, 0.65f, 0.6f },
                    { 92, 1.02f, 0.65f, 0.6f },  { -148, 0.88f, 0.50f, 0.5f },
                    { 148, 0.88f, 0.50f, 0.5f }, { 180, 0.85f, 0.45f, 0.4f } };
    const Vec3 bud = vec3_add(spot->on, vec3_scale(pine->eye, 0.06f));
    Sign sign = {
        .letter = (seed & 768) == 0 ? 'x' : '*',
        .tall_m = SIGN_TALL_M,
        .light = 0.85f * spot->light,
        .pos = bud,
        .normal = spot->normal,
        .seed = seed,
        .stuff = THING_NEEDLE,
    };
    add_sign(pine, &sign);
    for (int32_t i = 0; i < (int32_t)(sizeof NEEDLES / sizeof NEEDLES[0]); i++) {
        if (hash_unit(i, 1, seed) > NEEDLES[i].share) {
            continue;
        }
        const float turn = NEEDLES[i].turn_deg * PI_F / 180 + spot->leaning +
                           0.2f * (hash_unit(i, 3, seed) - 0.5f);
        const float out_m = NEEDLES[i].out * SIGN_TALL_M;
        sign.pos = vec3_add(bud, vec3_add(vec3_scale(pine->right, sinf(turn) * out_m),
                                          vec3_scale(pine->up, cosf(turn) * out_m)));
        sign.light = spot->light * NEEDLES[i].light;
        sign.seed = hash2_u32(i, 2, seed);
        add_needle(pine, &sign, turn);
    }
}

/* the letter whose stroke goes that way, clockwise from upright */
static void add_needle(Pine *pine, Sign *sign, float turn) {
    static const char UP[] = "||!Y", RIGHT[] = "///v", LEFT[] = "\\\\\\v", ASIDE[] = "--=~";
    const float lean = remainderf(turn, PI_F); /* a line has no head: -90 .. 90 degrees */
    const uint32_t any = sign->seed & 3;
    float straight = 0;
    if (fabsf(lean) < 0.24f) {
        sign->letter = UP[any];
    } else if (fabsf(lean) > 1.15f) {
        sign->letter = ASIDE[any];
        straight = copysignf(0.5f * PI_F, lean);
    } else {
        sign->letter = lean > 0 ? RIGHT[any] : LEFT[any];
        straight = copysignf(SLANT_RAD, lean);
    }
    sign->turn_rad = clampf(lean - straight, -SIGN_TURN_RAD, SIGN_TURN_RAD);
    add_sign(pine, sign);
}

/* One does not look through a crown: a ragged dark behind a spray, a space that things.glsl fills.
 */
static void add_dark(Pine *pine, const CloudSpot *spot, uint32_t seed) {
    const Sign dark = {
        .letter = ' ',
        .tall_m = 2 * DARK_HALF_M,
        .pos = spot->on,
        .normal = spot->normal,
        .seed = seed,
        .stuff = THING_NEEDLE,
    };
    put_letter(pine, &dark, DARK_HALF_M);
}

/* Not if something stands there already: half a letter is none. */
static void add_sign(Pine *pine, const Sign *sign) {
    const Ink ink = ink_of(pine, sign);
    const float near_m = nearness(pine, sign->pos);
    if (is_free(pine, &ink, near_m)) {
        take(pine, &ink, near_m, TAKEN);
        put_letter(pine, sign, 0.25f * sign->tall_m);
    }
}

/* It stands in the plane of the picture; place.x tells things.glsl which letter it is. */
static void put_letter(Pine *pine, const Sign *sign, float half_wide_m) {
    SolidMesh *mesh = pine->mesh;
    if (mesh->letter_count == mesh->letter_max) {
        mesh->left_out++;
        return;
    }
    mesh->letters[mesh->letter_count++] = (MeshLetter){
        .pos = sign->pos,
        .normal = sign->normal,
        .grain = vec3_add(vec3_scale(pine->up, -cosf(sign->turn_rad)),
                          vec3_scale(pine->right, -sinf(sign->turn_rad))),
        .half_m = { half_wide_m, 0.5f * sign->tall_m },
        .place = { (float)(sign->letter - ' '), sign->light },
        .seed = sign->seed,
        .stuff = sign->stuff,
    };
}

/* where the font puts its ink, as a stroke; measured on the atlas, in heights of a letter */
static Ink ink_of(const Pine *pine, const Sign *sign) {
    static const struct {
        const char *letters;
        float up, half_long, turn_rad, thick;
    } SHAPES[] = {
        { "|", -0.07f, 0.36f, 0, 0.06f },           { "!", 0.02f, 0.26f, 0, 0.06f },
        { "/", -0.02f, 0.32f, SLANT_RAD, 0.06f },   { "\\", -0.02f, 0.32f, -SLANT_RAD, 0.06f },
        { "(){}", -0.03f, 0.32f, 0, 0.08f },        { "-~", -0.03f, 0.18f, 0.5f * PI_F, 0.06f },
        { "=", -0.03f, 0.12f, 0.5f * PI_F, 0.14f }, { "*", 0.15f, 0, 0, 0.20f },
    };
    float up = -0.03f, half_long = 0, turn = 0, thick = 0.24f; /* any other letter: a round */
    for (int32_t i = 0; i < (int32_t)(sizeof SHAPES / sizeof SHAPES[0]); i++) {
        if (strchr(SHAPES[i].letters, sign->letter)) {
            up = SHAPES[i].up;
            half_long = SHAPES[i].half_long;
            turn = SHAPES[i].turn_rad;
            thick = SHAPES[i].thick;
        }
    }
    turn += sign->turn_rad;
    const Vec2 at = in_picture(pine, sign->pos);
    return (Ink){ { at.x, at.y + up * sign->tall_m },
                  vec2_scale((Vec2){ sinf(turn), cosf(turn) }, half_long * sign->tall_m),
                  fmaxf(thick * sign->tall_m, 0.5f * PICTURE_CELL_M) };
}

/* nothing there is nearer than near_m */
static bool is_free(const Pine *pine, const Ink *ink, float near_m) {
    const int32_t near_mm = (int32_t)(1000 * near_m);
    int32_t low[2], high[2];
    cells_of(ink, low, high);
    for (int32_t iy = low[1]; iy <= high[1]; iy++) {
        for (int32_t ix = low[0]; ix <= high[0]; ix++) {
            if (pine->nearest[iy][ix] > near_mm && covers(ink, ix, iy)) {
                return false;
            }
        }
    }
    return true;
}

/* what is nearer keeps its place */
static void take(Pine *pine, const Ink *ink, float near_m, int16_t mark) {
    const int32_t near_mm = (int32_t)(1000 * near_m);
    int32_t low[2], high[2];
    cells_of(ink, low, high);
    for (int32_t iy = low[1]; iy <= high[1]; iy++) {
        for (int32_t ix = low[0]; ix <= high[0]; ix++) {
            if (pine->nearest[iy][ix] < near_mm && covers(ink, ix, iy)) {
                pine->nearest[iy][ix] = mark;
            }
        }
    }
}

static bool covers(const Ink *ink, int32_t ix, int32_t iy) {
    const float half = 0.5f * PICTURE_CELLS;
    const Vec2 off = { ((float)ix + 0.5f - half) * PICTURE_CELL_M - ink->at.x,
                       ((float)iy + 0.5f - half) * PICTURE_CELL_M - ink->at.y };
    const float square = vec2_dot(ink->half_way, ink->half_way);
    const float along = square > 0 ? clampf(vec2_dot(off, ink->half_way) / square, -1, 1) : 0;
    return vec2_len(vec2_sub(off, vec2_scale(ink->half_way, along))) <= ink->thick;
}

/* the first and the last cell that it can touch, both on the plan */
static void cells_of(const Ink *ink, int32_t out_low[2], int32_t out_high[2]) {
    const float middle[2] = { ink->at.x, ink->at.y };
    const float half[2] = { fabsf(ink->half_way.x) + ink->thick,
                            fabsf(ink->half_way.y) + ink->thick };
    for (int32_t i = 0; i < 2; i++) {
        const float last = PICTURE_CELLS - 1, from = 0.5f * PICTURE_CELLS;
        out_low[i] = (int32_t)clampf((middle[i] - half[i]) / PICTURE_CELL_M + from, 0, last);
        out_high[i] = (int32_t)clampf((middle[i] + half[i]) / PICTURE_CELL_M + from, 0, last);
    }
}

/* metres to the right and up from the middle of the tree */
static Vec2 in_picture(const Pine *pine, Vec3 pos) {
    const Vec3 off = vec3_sub(pos, vec3_add(pine->foot, (Vec3){ 0, 0, MIDDLE_UP_M }));
    return (Vec2){ vec3_dot(off, pine->right), vec3_dot(off, pine->up) };
}

static float nearness(const Pine *pine, Vec3 pos) {
    return vec3_dot(vec3_sub(pos, pine->foot), pine->eye);
}
