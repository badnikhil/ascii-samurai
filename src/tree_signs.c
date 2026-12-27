#include "tree_signs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "tree_form.h"

#define SIGNS_MAX 200000
#define NEAR_TALL_M 0.078f /* 11 pixels from the usual distance */
#define FAR_TALL_M 0.130f
#define LETTER_WIDE 0.5f     /* a cell of the font is half as broad as high */
#define LOOKS_DOWN_RAD 0.80f /* 46 degrees: between the stages of the camera */
#define TURN_MOST_RAD 0.24f  /* no letter is turned further than this */
#define SLANT_RAD 0.43f      /* of a / in the font */
/* the plan of what is taken: as fine as a stroke, or two cross unseen */
#define PLAN_M 0.006f
#define PLAN_COLS 700
#define PLAN_ROWS 520

const float SIGN_CLOUD_M[SIGN_SIZES] = { 0.28f, 0.50f, 0.85f, 1.40f };

typedef struct { /* one sign of a spray: which way its stroke goes and how far out it stands */
    float turn_deg, out; /* clockwise from upright; in heights of a letter */
    float light, share;  /* and how often it is there */
} Stroke;
#define SPRAY_STROKES 12
typedef struct {
    const char *hearts;            /* four signs for the middle, or none */
    Stroke strokes[SPRAY_STROKES]; /* share 0: no more */
    Vec2 cell;                     /* from spray to spray, in heights of a letter */
    float outwards;                /* how far sprays lean out towards the sides of a cloud, rad */
    float dim, bright;             /* the light at the lower edge of a cloud and at its upper one */
    const char *leaves; /* four signs for the strokes; NULL: needles, lines by the way they go */
    float tall_m[SIGNS_FAR + 1]; /* beyond that twice as high in each range */
} Spray;

/* flowers in round bunches, one close to the other */
#define BLOSSOM_SPRAY(foliage)                                                                   \
    [foliage] = { "@8&%",                                                                        \
                  { { 0, 0.62f, 1.15f, 1 },                                                      \
                    { 60, 0.62f, 1.05f, 1 },                                                     \
                    { -60, 0.62f, 1.05f, 1 },                                                    \
                    { 120, 0.62f, 0.75f, 1 },                                                    \
                    { -120, 0.62f, 0.75f, 1 },                                                   \
                    { 180, 0.62f, 0.60f, 1 } },                                                  \
                  { 1.45f, 1.30f },                                                              \
                  0.0f,                                                                          \
                  0.45f,                                                                         \
                  1.30f,                                                                         \
                  "*&*8",                                                                        \
                  { 0.085f, 0.140f } }

static const Spray SPRAYS[FOLIAGES] = {
    /* needles that point away from the end of a twig, most of them upwards */
    [FOLIAGE_PINE] = { "x***",
                       { { 0, 0.98f, 1.20f, 1 },
                         { -28, 0.97f, 1.05f, 1 },
                         { 28, 0.97f, 1.05f, 1 },
                         { -58, 1.04f, 0.95f, 0.9f },
                         { 58, 1.04f, 0.95f, 0.9f },
                         { -84, 0.98f, 0.75f, 0.5f },
                         { 84, 0.98f, 0.75f, 0.5f },
                         { -148, 0.88f, 0.50f, 0.5f },
                         { 148, 0.88f, 0.50f, 0.5f },
                         { 180, 0.85f, 0.45f, 0.4f } },
                       { 1.95f, 1.75f },
                       0.75f,
                       0.22f,
                       1.90f,
                       NULL,
                       { NEAR_TALL_M, FAR_TALL_M } },
    /* a hanging sprig, a fan that opens downwards */
    [FOLIAGE_CEDAR] = { "^Y^v",
                        { { 180, 0.92f, 0.95f, 1 },
                          { -152, 0.92f, 1.05f, 1 },
                          { 152, 0.92f, 1.05f, 1 },
                          { -126, 1.00f, 0.90f, 0.9f },
                          { 126, 1.00f, 0.90f, 0.9f },
                          { -168, 1.75f, 0.62f, 0.8f },
                          { 168, 1.75f, 0.62f, 0.8f },
                          { 180, 1.80f, 0.50f, 0.5f } },
                        { 1.55f, 1.95f },
                        0.55f,
                        0.10f,
                        2.10f,
                        NULL,
                        { 0.095f, 0.150f } },
    /* a tuft of leaves that hang from one twig, the lower ones in the shade of the others */
    [FOLIAGE_MAPLE] = { "**x*",
                        { { 60, 0.60f, 1.15f, 0.9f },
                          { -60, 0.60f, 1.00f, 0.9f },
                          { 118, 0.68f, 0.70f, 0.9f },
                          { -118, 0.68f, 0.60f, 0.9f },
                          { 178, 0.75f, 0.45f, 0.9f },
                          { 92, 1.15f, 0.55f, 0.6f },
                          { -92, 1.15f, 0.55f, 0.6f },
                          { 150, 1.25f, 0.32f, 0.6f },
                          { -150, 1.25f, 0.32f, 0.6f } },
                        { 1.90f, 1.50f },
                        0.15f,
                        0.10f,
                        2.00f,
                        "*x*v",
                        { 0.115f, 0.175f } },
    [FOLIAGE_CHERRY] = { "%&%8",
                         { { 50, 0.62f, 1.10f, 0.9f },
                           { -50, 0.62f, 1.00f, 0.9f },
                           { 100, 0.66f, 0.70f, 0.9f },
                           { -100, 0.66f, 0.65f, 0.9f },
                           { 152, 0.72f, 0.45f, 0.9f },
                           { -152, 0.72f, 0.40f, 0.9f },
                           { 180, 1.25f, 0.30f, 0.7f },
                           { 125, 1.20f, 0.38f, 0.6f },
                           { -125, 1.20f, 0.38f, 0.6f } },
                         { 1.80f, 1.65f },
                         0.15f,
                         0.10f,
                         2.00f,
                         "%&x*",
                         { 0.105f, 0.165f } },
    [FOLIAGE_WEEPING] = { "%&%8",
                         { { 50, 0.62f, 1.10f, 0.9f },
                           { -50, 0.62f, 1.00f, 0.9f },
                           { 100, 0.66f, 0.70f, 0.9f },
                           { -100, 0.66f, 0.65f, 0.9f },
                           { 152, 0.72f, 0.45f, 0.9f },
                           { -152, 0.72f, 0.40f, 0.9f },
                           { 180, 1.25f, 0.30f, 0.7f },
                           { 125, 1.20f, 0.38f, 0.6f },
                           { -125, 1.20f, 0.38f, 0.6f } },
                         { 1.80f, 1.65f },
                         0.15f,
                         0.10f,
                         2.00f,
                         "%&x*",
                         { 0.105f, 0.165f } },
BLOSSOM_SPRAY(FOLIAGE_BLOSSOM), BLOSSOM_SPRAY(FOLIAGE_WEEPING_BLOSSOM),
};
/* how far a cloud reaches, by the way from its middle: a few lobes, or it is an egg */
#define LOBES 5
#define LOBE_DEEP 0.14f
#define RAGGED 0.24f /* single sprays stand so far out over the rim */

typedef struct {
    TreeSigns *out;
    const Spray *spray;
    Foliage foliage;
    Vec2 half_m;  /* of the cloud in the picture */
    float tall_m; /* of its signs */
    float side;   /* of the tree: -1, 0, 1 */
    uint32_t seed;
    uint8_t (*taken)[PLAN_COLS];
} Layout;

typedef struct { /* a stroke of ink: its middle, half its length, its half breadth */
    Vec2 at, half_way;
    float thick;
} Ink;

static void lay_out_cloud(Layout *l);
static void add_spray(Layout *l, Vec2 on, uint32_t seed);
static float reach_of(const Layout *l, Vec2 on);
static float light_at(const Layout *l, Vec2 on);
static void add_stroke(Layout *l, TreeSign *sign, float turn);
static bool add_sign(Layout *l, const TreeSign *sign);
static Ink ink_of(const Layout *l, const TreeSign *sign);
static bool take(Layout *l, const Ink *ink);
static bool covers(const Ink *ink, int32_t col, int32_t row);
static void add_bark(TreeSigns *out, SignRange range);
static bool put(TreeSigns *out, const TreeSign *sign);

bool tree_signs_make(TreeSigns *out) {
    *out = (TreeSigns){ .signs = malloc(SIGNS_MAX * sizeof *out->signs) };
    uint8_t (*taken)[PLAN_COLS] = malloc(PLAN_ROWS * sizeof *taken);
    if (!out->signs || !taken) {
        fprintf(stderr, "tree signs: out of memory\n");
        free(taken);
        tree_signs_free(out);
        return false;
    }
    for (int32_t i = 0; i < SIGN_PATTERNS * SIGN_RANGES; i++) {
        const int32_t pattern = i / SIGN_RANGES, range = i % SIGN_RANGES;
        const Foliage foliage = (Foliage)(pattern / (SIGN_SIDES * SIGN_SIZES));
        static const TreeKind WORN_BY[FOLIAGES] = { TREE_PINE,    TREE_CEDAR,  TREE_MAPLE,
                                                    TREE_CHERRY,  TREE_WEEPING, TREE_CHERRY,
                                                    TREE_WEEPING };
        const CloudShape shape = TREE_CLOUD_SHAPE[WORN_BY[foliage]];
        const float half_m = SIGN_CLOUD_M[pattern % SIGN_SIZES];
        const float up =
            hypotf(shape.deep * sinf(LOOKS_DOWN_RAD), shape.high * cosf(LOOKS_DOWN_RAD));
        Layout layout = { .out = out,
                          .spray = &SPRAYS[foliage],
                          .foliage = foliage,
                          .half_m = { half_m, up * half_m },
                          .tall_m = range <= SIGNS_FAR
                                        ? SPRAYS[foliage].tall_m[range]
                                        : SPRAYS[foliage].tall_m[SIGNS_FAR] *
                                              (float)(1 << (range - SIGNS_FAR)),
                          .side = (float)(pattern / SIGN_SIZES % SIGN_SIDES - 1),
                          .seed = hash2_u32(pattern, range, 500),
                          .taken = taken };
        memset(taken, 0, PLAN_ROWS * sizeof *taken);
        const int32_t first = out->count;
        lay_out_cloud(&layout);
        out->foliage[pattern][range] = (SignRun){ first, out->count - first };
    }
    free(taken);
    for (int32_t range = 0; range < SIGN_RANGES; range++) {
        add_bark(out, (SignRange)range);
    }
    return true;
}

void tree_signs_free(TreeSigns *signs) {
    free(signs->signs);
    *signs = (TreeSigns){ 0 };
}

Foliage tree_signs_foliage(TreeKind kind, bool in_bloom) {
    if (in_bloom) {
        return kind == TREE_WEEPING ? FOLIAGE_WEEPING_BLOSSOM : FOLIAGE_BLOSSOM;
    }
    return (Foliage)kind; /* in the same order */
}

int32_t tree_signs_pattern(Foliage foliage, float side, float half_m) {
    const int32_t third = side < -0.25f ? 0 : side > 0.25f ? 2 : 1;
    int32_t size = foliage >= FOLIAGE_BLOSSOM ? 0 : 1; /* the nearest by ratio */
    while (size + 1 < SIGN_SIZES && half_m * half_m > SIGN_CLOUD_M[size] * SIGN_CLOUD_M[size + 1]) {
        size++;
    }
    return ((int32_t)foliage * SIGN_SIDES + third) * SIGN_SIZES + size;
}

/* sprays on a loose net all over it, ragged at the edge */
static void lay_out_cloud(Layout *l) {
    const Vec2 cell = vec2_scale(l->spray->cell, l->tall_m);
    const int32_t cols = (int32_t)(1.25f * l->half_m.x / cell.x) + 1;
    const int32_t rows = (int32_t)(1.25f * l->half_m.y / cell.y) + 1;
    for (int32_t i = 0; i < (2 * cols + 1) * (2 * rows + 1); i++) {
        /* from the top down, so that the upper ones stand whole */
        const int32_t ix = i % (2 * cols + 1) - cols, iy = rows - i / (2 * cols + 1);
        const uint32_t own = hash2_u32(ix, iy, l->seed);
        const float strays = ix == 0 && iy == 0 ? 0 : 1; /* a small cloud has only this one */
        const Vec2 loose = { strays * (unit_from_u32(hash_u32(own + 1)) - 0.5f),
                             strays * (unit_from_u32(hash_u32(own + 2)) - 0.5f) };
        const Vec2 on = { ((float)ix + 0.5f * (float)(iy & 1) + 0.55f * loose.x) * cell.x /
                              l->half_m.x,
                          ((float)iy + 0.55f * loose.y) * cell.y / l->half_m.y };
        if (vec2_len(on) < reach_of(l, on) + RAGGED * unit_from_u32(hash_u32(own + 3))) {
            add_spray(l, on, own);
        }
    }
}

static float reach_of(const Layout *l, Vec2 on) {
    const float turn = atan2f(on.y, on.x), start = 2 * PI_F * unit_from_u32(l->seed);
    return 0.88f + LOBE_DEEP * sinf(LOBES * turn + start) * cosf(2 * turn - start);
}

static void add_spray(Layout *l, Vec2 on, uint32_t seed) {
    const Spray *spray = l->spray;
    const float light = light_at(l, on), leaning = spray->outwards * (on.x + 0.8f * l->side);
    TreeSign sign = {
        .on = on,
        .tall_m = l->tall_m,
        .light = light * lerpf(0.55f, 1.15f, unit_from_u32(hash_u32(seed + 4))),
        .glyph = (float)(spray->hearts[seed >> 8 & 3] - ' '),
        .seed = seed,
    };
    add_sign(l, &sign);
    for (int32_t i = 0; i < SPRAY_STROKES && spray->strokes[i].share > 0; i++) {
        const Stroke *stroke = &spray->strokes[i];
        const uint32_t own = hash2_u32(i, 1, seed);
        if (unit_from_u32(own) > stroke->share) {
            continue;
        }
        const float turn =
            stroke->turn_deg * PI_F / 180 + leaning + 0.25f * (unit_from_u32(hash_u32(own)) - 0.5f);
        const float out_m = stroke->out * l->tall_m;
        sign.aside_m = (Vec2){ sinf(turn) * out_m, cosf(turn) * out_m };
        sign.light = light * stroke->light;
        sign.seed = own;
        add_stroke(l, &sign, turn);
    }
}

/* bright at its upper edge and dim at the lower: so one cloud stands out before the next */
static float light_at(const Layout *l, Vec2 on) {
    return lerpf(l->spray->dim, l->spray->bright, clampf(0.5f + 0.6f * on.y, 0, 1));
}

/* the letter whose stroke goes that way, clockwise from upright */
static void add_stroke(Layout *l, TreeSign *sign, float turn) {
    static const char UP[] = "||!|", RIGHT[] = "///v", LEFT[] = "\\\\\\v", ASIDE[] = "--~-";
    const float lean = remainderf(turn, PI_F); /* a line has no head: -90 .. 90 degrees */
    const uint32_t any = sign->seed & 3;
    if (l->spray->leaves) {
        sign->glyph = (float)(l->spray->leaves[any] - ' ');
        sign->turn_rad = 2 * TURN_MOST_RAD * (unit_from_u32(hash_u32(sign->seed)) - 0.5f);
        add_sign(l, sign);
        return;
    }
    float straight = 0;
    char letter = UP[any];
    if (fabsf(lean) > 1.15f) {
        letter = ASIDE[any];
        straight = copysignf(0.5f * PI_F, lean);
    } else if (fabsf(lean) >= 0.24f) {
        letter = lean > 0 ? RIGHT[any] : LEFT[any];
        straight = copysignf(SLANT_RAD, lean);
    }
    sign->glyph = (float)(letter - ' ');
    sign->turn_rad = clampf(lean - straight, -TURN_MOST_RAD, TURN_MOST_RAD);
    add_sign(l, sign);
}

/* Not if something stands there already: half a letter is none. */
static bool add_sign(Layout *l, const TreeSign *sign) {
    const Ink ink = ink_of(l, sign);
    return take(l, &ink) && put(l->out, sign);
}

/* where the font puts its ink, as a stroke; measured on the atlas, in heights of a letter */
static Ink ink_of(const Layout *l, const TreeSign *sign) {
    static const struct {
        const char *letters;
        float up, half_long, turn_rad, thick;
    } SHAPES[] = {
        { "|", -0.07f, 0.36f, 0, 0.06f },
        { "!", 0.02f, 0.26f, 0, 0.06f },
        { "/", -0.02f, 0.32f, SLANT_RAD, 0.06f },
        { "\\", -0.02f, 0.32f, -SLANT_RAD, 0.06f },
        { "-~", -0.03f, 0.18f, 0.5f * PI_F, 0.06f },
        { "=", -0.03f, 0.12f, 0.5f * PI_F, 0.14f },
        { "*^", 0.15f, 0, 0, 0.20f },
    };
    float up = -0.03f, half_long = 0, turn = 0, thick = 0.24f; /* any other letter: a round */
    const char letter = (char)((int32_t)sign->glyph + ' ');
    for (int32_t i = 0; i < (int32_t)(sizeof SHAPES / sizeof SHAPES[0]); i++) {
        if (strchr(SHAPES[i].letters, letter)) {
            up = SHAPES[i].up;
            half_long = SHAPES[i].half_long;
            turn = SHAPES[i].turn_rad;
            thick = SHAPES[i].thick;
        }
    }
    turn += sign->turn_rad;
    return (Ink){ { sign->on.x * l->half_m.x + sign->aside_m.x,
                    sign->on.y * l->half_m.y + sign->aside_m.y + up * sign->tall_m },
                  vec2_scale((Vec2){ sinf(turn), cosf(turn) }, half_long * sign->tall_m),
                  fmaxf(thick * sign->tall_m, 0.5f * PLAN_M) };
}

/* false, and nothing is taken, when something stands there */
static bool take(Layout *l, const Ink *ink) {
    const float reach_x = fabsf(ink->half_way.x) + ink->thick;
    const float reach_y = fabsf(ink->half_way.y) + ink->thick;
    const int32_t col0 = floor_to_i32((ink->at.x - reach_x) / PLAN_M) + PLAN_COLS / 2;
    const int32_t col1 = floor_to_i32((ink->at.x + reach_x) / PLAN_M) + PLAN_COLS / 2;
    const int32_t row0 = floor_to_i32((ink->at.y - reach_y) / PLAN_M) + PLAN_ROWS / 2;
    const int32_t row1 = floor_to_i32((ink->at.y + reach_y) / PLAN_M) + PLAN_ROWS / 2;
    if (col0 < 0 || row0 < 0 || col1 >= PLAN_COLS || row1 >= PLAN_ROWS) {
        return false;
    }
    for (int32_t pass = 0; pass < 2; pass++) {
        for (int32_t row = row0; row <= row1; row++) {
            for (int32_t col = col0; col <= col1; col++) {
                if (!covers(ink, col, row)) {
                    continue;
                }
                if (l->taken[row][col] && pass == 0) {
                    return false;
                }
                l->taken[row][col] = (uint8_t)pass;
            }
        }
    }
    return true;
}

static bool covers(const Ink *ink, int32_t col, int32_t row) {
    const Vec2 off = { ((float)(col - PLAN_COLS / 2) + 0.5f) * PLAN_M - ink->at.x,
                       ((float)(row - PLAN_ROWS / 2) + 0.5f) * PLAN_M - ink->at.y };
    const float square = vec2_dot(ink->half_way, ink->half_way);
    const float along = square > 0 ? clampf(vec2_dot(off, ink->half_way) / square, -1, 1) : 0;
    return vec2_len(vec2_sub(off, vec2_scale(ink->half_way, along))) <= ink->thick;
}

/* Rows across the wood, as many columns as there could be: the shader leaves out what a thin piece
 * has no room for. */
static void add_bark(TreeSigns *out, SignRange range) {
    static const char SIGNS[] = "|)|({|!/|(}|\\|)|";
    const int32_t part = 1 << range; /* far: every other row and column, and so on */
    const int32_t first = out->count;
    for (int32_t i = 0; i < BARK_ROWS / part * (BARK_COLS / part); i++) {
        const uint32_t own = hash2_u32(i, (int32_t)range, 900);
        const TreeSign sign = {
            .on = { (float)(i % (BARK_COLS / part)), (float)(i / (BARK_COLS / part)) },
            .turn_rad = 0.2f * (unit_from_u32(hash_u32(own)) - 0.5f),
            .tall_m = 0.105f * (float)part,
            .light = lerpf(0.55f, 1.35f, unit_from_u32(hash_u32(own + 1))),
            .glyph = (float)(SIGNS[own >> 8 & 15] - ' '),
            .seed = own,
        };
        put(out, &sign);
    }
    out->bark[range] = (SignRun){ first, out->count - first };
}

static bool put(TreeSigns *out, const TreeSign *sign) {
    if (out->count == SIGNS_MAX) {
        return false;
    }
    out->signs[out->count++] = *sign;
    return true;
}
