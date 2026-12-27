#include "look_trees.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"

#define CLOUDS_MAX 14000 /* in one list: the thickest forest throws the shadows of 8 500 */
#define WOOD_MAX 7000
#define SEEN_M                                                                        \
    75.0f /* from what the camera looks at: past the upper edge of the widest picture \
           */
/* a shadow is looked for within so far of what the camera looks at: for the sharp map as wide as
 * that is, for the other as far as the picture shows ground, a share of the camera's distance.
 * PERF: with 34 m at any distance 8 500 clouds of the thickest forest were cast, now some 1 500 */
#define CAST_SHARP_M 9.0f
#define CAST_SHARE 0.62f
#define CAST_LOOKS_DOWN 0.74f /* the usual camera: the sine of 48 degrees */
#define CAST_MOST_M 14.0f
#define CAST_WOOD_M 0.055f     /* a thinner twig is not on the wide map, nor in the water */
#define SHADOW_LONGEST_M 60.0f /* and no farther from the tree that throws it */
/* The larger signs of each range come as the smaller ones go. Metres from the eye through the usual
 * lens; through a wide one all looks farther off. PERF: seen level, 7 000 clouds of the forest are
 * in the picture, most of them small, and each corner of a sign takes its light by itself. */
static const float RANGE_FROM_M[SIGN_RANGES] = { 0, 36, 110, 210 };
static const float RANGE_ALL_M[SIGN_RANGES] = { 0, 46, 140, 260 };
/* PERF: flowers are many and pale, and may wear the larger signs sooner, most when time is short;
 * and from here on a coarse ball will do under them */
#define BLOSSOM_LOOKS_FARTHER 2.0f
#define BLOSSOM_LEAST_WORK 2.8f
#define BLOSSOM_MERGES_SOONER 2.2f
#define BLOSSOM_COARSE_M 26.0f
#define CAST_TWIG_M 0.020f /* a cherry in bloom throws no sharp shadow of what is thinner */
#define FAR_LEAST_WORK \
    0.75f /* at the lowest quality they begin so much nearer; at 0.45 balls on sticks */
/* there the clouds on the rim of a larger one go into it, and it grows by that */
#define MERGED_RANGE SIGNS_FARTHER
#define MERGED_GROWS 0.45f
#define FADES_FROM_M 64.0f /* the last trees grow out of the ground from SEEN_M to here */
/* A crown does not close round the lens: what comes nearer than this shrinks away. */
#define LENS_CLEAR_M 1.2f
#define LENS_FREE_M 3.5f
/* A cloud swings on its bough, a heavy one more slowly. The wind bends the bough by its pressure,
 * and eddies swing it about that, along the wind and half as far up and down; by eye. */
#define BOUGH_BENT_M 0.30f   /* at BOUGH_FULL_MPS, */
#define BOUGH_FULL_MPS 10.0f /* past that it gives way no more */
#define BOUGH_SWINGS 0.50f   /* of what it is bent */
#define BOUGH_RAD_S 4.2f     /* of a cloud half a metre broad to each side */
#define STRING_RAD_S 2.3f    /* a pendulum of 2 m */
#define STRING_LAGS 0.9f     /* rad for each metre down */
#define STRING_BENT 0.9f     /* metres aside for each metre down, at BOUGH_FULL_MPS */
#define STRING_SWINGS 0.7f
#define BARK_IN_CROWN 0.45f  /* the light that wood among the leaves gets */
#define UPRIGHT_RAD 0.24f    /* wood that leans more than this wears slanted signs, */
#define LEVEL_RAD 1.15f      /* and more than this flat ones */
#define SLANT_RAD 0.43f      /* of a / in the font */
#define LETTER_TURN_RAD 0.24f

typedef struct { /* the edges of the picture */
    Vec3 eye, fwd, right, up;
    float across, over;             /* tangents of half the angles of view */
    float slack_across, slack_over; /* what a radius counts for at a slanted edge */
} Edges;

typedef struct { /* one tree in one frame */
    const Tree *tree;
    Vec3 foot; /* from the origin */
    Vec2 tip_m;
    TreeDress dress;
    Vec2 wind;    /* its way */
    float blow;   /* its pressure against that at BOUGH_FULL_MPS, 0..1 */
    float merged; /* 0..1: rims have gone into their clouds */
    float grown;  /* 1, less at the edge of what is shown */
    bool in_sight, in_water, casts[TREE_SHADOW_MAPS];
} Shown;

static bool parts_init(TreeParts *parts, int32_t capacity);
static Edges edges_of(const TreesSeen *seen);
static bool is_in_sight(const Edges *edges, Vec3 middle, float radius_m);
static bool is_in_water(const TreesSeen *seen, const Edges *edges, Vec3 middle, float radius_m);
static bool throws_shadow(const TreesSeen *seen, const Tree *tree, float reach_m);
static void collect_tree(LookTrees *look, const TreesSeen *seen, int32_t i);
static void collect_clouds(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i);
static void collect_wood(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i);
static Vec3 bent(const Shown *shown, Vec3 at);
static float faces_light(const Tree *tree, const TreeCloud *cloud, Vec3 to_light);
static Vec3 bough_aside(const Shown *shown, const TreeCloud *cloud, float time_s);
static float free_of_lens(const TreesSeen *seen, Vec3 at, float radius_m);
static float looks_far_m(const TreesSeen *seen, Vec3 at);
static float in_range(const TreesSeen *seen, float far_m, int32_t range);
static float at_least_in(const TreesSeen *seen, float far_m, int32_t range);
static void set_grain(TreePart *part, const OrbitView *camera);
static void sort_by_pattern(LookTrees *look, const TreesSeen *seen);
static void put(TreeParts *parts, const TreePart *part);
static float smooth(float v, float from, float to);

bool look_trees_init(LookTrees *look) {
    memset(look, 0, sizeof *look);
    if (parts_init(&look->clouds, CLOUDS_MAX) && parts_init(&look->far_clouds, CLOUDS_MAX) &&
        parts_init(&look->cast_clouds[0], CLOUDS_MAX) &&
        parts_init(&look->cast_clouds[1], CLOUDS_MAX) &&
        parts_init(&look->mirrored_clouds, CLOUDS_MAX) &&
        parts_init(&look->mirrored_wood, WOOD_MAX) &&
        parts_init(&look->signed_clouds, 4 * CLOUDS_MAX) && parts_init(&look->wood, WOOD_MAX) &&
        parts_init(&look->cast_wood[0], WOOD_MAX) && parts_init(&look->cast_wood[1], WOOD_MAX) &&
        parts_init(&look->signed_wood[SIGNS_NEAR], WOOD_MAX) &&
        parts_init(&look->signed_wood[SIGNS_FAR], WOOD_MAX) &&
        parts_init(&look->signed_wood[SIGNS_FARTHER], WOOD_MAX) &&
        parts_init(&look->signed_wood[SIGNS_FARTHEST], WOOD_MAX)) {
        return true;
    }
    look_trees_shutdown(look);
    return false;
}

void look_trees_shutdown(LookTrees *look) {
    TreeParts *const all[] = { &look->clouds,
                               &look->far_clouds,
                               &look->wood,
                               &look->cast_clouds[0],
                               &look->cast_clouds[1],
                               &look->cast_wood[0],
                               &look->cast_wood[1],
                               &look->mirrored_clouds,
                               &look->mirrored_wood,
                               &look->signed_clouds,
                               &look->signed_wood[SIGNS_NEAR],
                               &look->signed_wood[SIGNS_FAR],
                               &look->signed_wood[SIGNS_FARTHER],
                               &look->signed_wood[SIGNS_FARTHEST] };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        free(all[i]->items);
    }
    tree_shapes_free(&look->shapes);
    memset(look, 0, sizeof *look);
}

static bool parts_init(TreeParts *parts, int32_t capacity) {
    *parts = (TreeParts){ malloc((size_t)capacity * sizeof *parts->items), 0, capacity };
    return parts->items != NULL;
}

void look_trees_collect(LookTrees *look, const TreesSeen *seen) {
    TreeShapes *shapes = &look->shapes;
    const Trees *trees = seen->trees;
    look->clouds.count = look->far_clouds.count = look->wood.count = 0;
    for (int32_t map = 0; map < TREE_SHADOW_MAPS; map++) {
        look->cast_clouds[map].count = look->cast_wood[map].count = 0;
    }
    for (int32_t range = 0; range < SIGN_RANGES; range++) {
        look->signed_wood[range].count = 0;
    }
    look->signed_clouds.count = look->mirrored_clouds.count = look->mirrored_wood.count = 0;
    memset(look->by_pattern, 0, sizeof look->by_pattern);
    if (shapes->made_from != trees->items || shapes->made_count != trees->count) {
        if (!tree_shapes_make(shapes, trees)) { /* then there are none in the picture */
            return;
        }
    }
    const Vec2 about = { seen->about.x, seen->about.y };
    const TreeSquares near = trees_squares(trees, about, SEEN_M);
    /* PERF: from near to far: the card leaves out at once what a nearer crown hides */
    const int32_t rows = near.y1 - near.y0, cols = near.x1 - near.x0;
    const Vec3 fwd = seen->camera->fwd;
    for (int32_t row = 0; row <= rows; row++) {
        const int32_t y = fwd.y < 0 ? near.y1 - row : near.y0 + row;
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t col = 0; col <= cols; col++) {
            const int32_t x = fwd.x < 0 ? near.x1 - col : near.x0 + col;
            for (int32_t i = first[x]; i < first[x + 1]; i++) {
                collect_tree(look, seen, i);
            }
        }
    }
    sort_by_pattern(look, seen);
}

/* seen level the picture shows more ground than from above */
static float cast_reach_m(const OrbitView *camera) {
    const float level = CAST_LOOKS_DOWN / fmaxf(-camera->fwd.z, 0.2f);
    return fminf(CAST_SHARE * camera->far_m * fmaxf(level, 1), CAST_MOST_M);
}

static void collect_tree(LookTrees *look, const TreesSeen *seen, int32_t i) {
    const Tree *tree = &seen->trees->items[i];
    const TreeSway *sway = &seen->trees->sway[i];
    const Edges edges = edges_of(seen);
    const float half_m = 0.5f * tree->height_m;
    const Vec3 middle = vec3_add(tree->foot, (Vec3){ 0, 0, half_m });
    Shown shown = {
        .tree = tree,
        .foot = vec3_sub(tree->foot, seen->origin),
        .in_sight = is_in_sight(&edges, middle, half_m + 1.3f * tree->crown_m),
        .in_water = is_in_water(seen, &edges, middle, half_m + 1.3f * tree->crown_m),
        .casts = { throws_shadow(seen, tree, CAST_SHARP_M),
                   throws_shadow(seen, tree, cast_reach_m(seen->camera)) },
    };
    if (!shown.in_sight && !shown.in_water && !shown.casts[0] && !shown.casts[1]) {
        return;
    }
    shown.tip_m = vec2_lerp(sway->prev_tip_m, sway->tip_m, seen->alpha);
    shown.dress = tree_dress(tree, seen->day_of_year);
    const float far_m = looks_far_m(seen, vec3_sub(middle, seen->origin));
    const float sooner = shown.dress.in_bloom ? lerpf(BLOSSOM_MERGES_SOONER, 1, seen->far_quality) : 1;
    shown.merged = at_least_in(seen, sooner * far_m, MERGED_RANGE);
    shown.grown = 1 - smooth(hypotf(tree->foot.x - seen->about.x, tree->foot.y - seen->about.y),
                             FADES_FROM_M, SEEN_M);
    const Vec2 wind =
        seen->wind ? wind_at_ref(seen->wind, tree->foot.x, tree->foot.y) : (Vec2){ 0, 0 };
    const float share = vec2_len(wind) / BOUGH_FULL_MPS;
    shown.wind = vec2_scale(wind, 1 / fmaxf(vec2_len(wind), 1e-3f));
    shown.blow = fminf(share * share, 1);
    collect_clouds(look, seen, &shown, i);
    collect_wood(look, seen, &shown, i);
}

static Edges edges_of(const TreesSeen *seen) {
    const float over = seen->camera->half_view, across = over * seen->aspect;
    return (Edges){ seen->camera->eye,
                    seen->camera->fwd,
                    seen->camera->right,
                    seen->camera->up,
                    across,
                    over,
                    sqrtf(1 + across * across),
                    sqrtf(1 + over * over) };
}

static bool is_in_sight(const Edges *edges, Vec3 middle, float radius_m) {
    const Vec3 way = vec3_sub(middle, edges->eye);
    const float ahead_m = vec3_dot(way, edges->fwd);
    return ahead_m > -radius_m &&
           fabsf(vec3_dot(way, edges->right)) <
               edges->across * ahead_m + radius_m * edges->slack_across &&
           fabsf(vec3_dot(way, edges->up)) < edges->over * ahead_m + radius_m * edges->slack_over;
}

/* The same for what a canal shows of it, which hangs under the water as high as it stands over it.
 * PERF: only what the eye sees through the canal: of all trees round it that is a small part. */
static bool is_in_water(const TreesSeen *seen, const Edges *edges, Vec3 middle, float radius_m) {
    const Canal *canal = &seen->canal;
    middle.z = 2 * canal->water_m - middle.z;
    const float eye_m = edges->eye.z - canal->water_m;
    if (!canal->is_there || eye_m <= 0 || !is_in_sight(edges, middle, radius_m)) {
        return false;
    }
    const float to = eye_m / fmaxf(edges->eye.z - middle.z, eye_m); /* where the look goes in */
    const Vec3 in = vec3_lerp(edges->eye, middle, to);
    return fabsf(in.x - canal->middle_m.x) < canal->half_m.x + radius_m &&
           fabsf(in.y - canal->middle_m.y) < canal->half_m.y + radius_m;
}

/* whether its shadow, a line on level ground, comes near what the camera looks at */
static bool throws_shadow(const TreesSeen *seen, const Tree *tree, float reach_m) {
    const Vec3 light = seen->to_light;
    const Vec2 from = { seen->about.x - tree->foot.x, seen->about.y - tree->foot.y };
    const Vec2 level = { -light.x, -light.y };
    const float slant = vec2_len(level);
    const float long_m = fminf(tree->height_m * slant / fmaxf(light.z, 0.05f), SHADOW_LONGEST_M);
    const float along_m = slant > 1e-4f ? clampf(vec2_dot(from, level) / slant, 0, long_m) : 0;
    const Vec2 nearest = vec2_scale(level, along_m / fmaxf(slant, 1e-4f));
    return vec2_len(vec2_sub(from, nearest)) < reach_m + tree->crown_m;
}

/* The sharp map is a square round her as the light sees it: is the place, from the origin, within
 * the circle round that square? */
static bool is_on_sharp_map(const TreesSeen *seen, Vec3 at, float radius_m) {
    const Vec3 off = vec3_sub(vec3_add(at, seen->origin), seen->about);
    const Vec3 aside = vec3_sub(off, vec3_scale(seen->to_light, vec3_dot(off, seen->to_light)));
    return vec3_len(aside) < CAST_SHARP_M + radius_m;
}

static void collect_clouds(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i) {
    const TreeShapes *shapes = &look->shapes;
    const Edges edges = edges_of(seen);
    const CloudShape shape = TREE_CLOUD_SHAPE[shown->tree->kind];
    const Vec3 rgb = shown->dress.colour;
    if (shown->dress.leaves <= 0) {
        return;
    }
    const Foliage foliage = tree_signs_foliage((TreeKind)shown->tree->kind, shown->dress.in_bloom);
    for (int32_t c = shapes->first_cloud[i]; c < shapes->first_cloud[i + 1]; c++) {
        const TreeCloud *cloud = &shapes->clouds[c];
        const float size =
            shown->grown * (cloud->on_rim ? 1 - shown->merged : 1 + MERGED_GROWS * shown->merged);
        if (size <= 0) {
            continue;
        }
        const float own = unit_from_u32(cloud->seed);
        const Vec3 at =
            vec3_add(bent(shown, cloud->middle), bough_aside(shown, cloud, seen->time_s));
        /* PERF: every cloud of its own goes as the leaves fall, not all of them a little */
        const float left = smooth(shown->dress.leaves * 1.3f - 0.3f * own, 0, 1);
        const float half_m = cloud->half_m * size * left * free_of_lens(seen, at, cloud->half_m);
        if (half_m < 0.05f) {
            continue;
        }
        const float side = vec3_dot(cloud->out, seen->camera->right);
        const TreePart part = { { at.x, at.y, at.z, half_m },
                                { shape.deep, shape.high, side,
                                  faces_light(shown->tree, cloud, seen->to_light) },
                                { rgb.x, rgb.y, rgb.z, cloud->light },
                                { 1, own, (float)foliage, shown->blow } };
        /* PERF: a cherry in bloom has 250 clouds: the large ones will do for its shadow */
        const bool casts = !shown->dress.in_bloom ||
                           (!cloud->on_rim && seen->to_light.z > TREE_BLOOM_CASTS_FROM);
        if (casts && shown->casts[0] && is_on_sharp_map(seen, at, half_m)) {
            put(&look->cast_clouds[0], &part);
        }
        if (casts && shown->casts[1]) {
            put(&look->cast_clouds[1], &part);
        }
        const Vec3 stands = vec3_add(at, seen->origin);
        if (shown->in_water && is_in_water(seen, &edges, stands, half_m)) {
            put(&look->mirrored_clouds, &part);
        }
        if (shown->in_sight && is_in_sight(&edges, stands, half_m)) {
            const bool is_coarse =
                shown->merged > 0 ||
                (shown->dress.in_bloom && looks_far_m(seen, at) > BLOSSOM_COARSE_M);
            put(is_coarse ? &look->far_clouds : &look->clouds, &part);
        }
    }
}

static void collect_wood(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i) {
    static const Vec3 BARK[TREE_KINDS] = { { 0.46f, 0.31f, 0.36f },
                                           { 0.52f, 0.27f, 0.19f },
                                           { 0.40f, 0.36f, 0.34f },
                                           { 0.34f, 0.25f, 0.27f },
                                           { 0.34f, 0.25f, 0.27f } };
    const TreeShapes *shapes = &look->shapes;
    const Edges edges = edges_of(seen);
    const Vec3 rgb = BARK[shown->tree->kind];
    for (int32_t w = shapes->first_wood[i]; w < shapes->first_wood[i + 1]; w++) {
        const TreeWood *wood = &shapes->wood[w];
        /* PERF: a bough far off is less than a pixel thick, and there are ten to a tree */
        const float kept = wood->to_swing > 0 ? 1 - shown->merged : 1;
        if (kept <= 0) {
            continue;
        }
        Vec3 from = bent(shown, wood->from), to = bent(shown, wood->to);
        const int32_t cloud = shapes->first_cloud[i] + wood->cloud;
        if (wood->to_swing > 0 && cloud < shapes->first_cloud[i + 1]) {
            const Vec3 aside = bough_aside(shown, &shapes->clouds[cloud], seen->time_s);
            from = vec3_add(from, vec3_scale(aside, wood->from_swing));
            to = vec3_add(to, vec3_scale(aside, wood->to_swing));
        }
        const Vec3 middle = vec3_lerp(from, to, 0.5f);
        const float half_m = 0.5f * vec3_len(vec3_sub(to, from)) + wood->from_m;
        const float thick = kept * shown->grown * free_of_lens(seen, middle, half_m);
        if (thick <= 0) {
            continue;
        }
        const float light = wood->to.z > shown->tree->crown_base_m ? BARK_IN_CROWN : 1;
        TreePart part = { { from.x, from.y, from.z, wood->from_m * thick },
                          { to.x, to.y, to.z, wood->to_m * thick },
                          { rgb.x, rgb.y, rgb.z, light },
                          { 1, unit_from_u32(wood->seed), 0, 0 } };
        const bool is_twig = shown->dress.in_bloom && wood->from_m < CAST_TWIG_M;
        if (shown->casts[0] && !is_twig && is_on_sharp_map(seen, middle, half_m)) {
            put(&look->cast_wood[0], &part);
        }
        if (shown->casts[1] && (wood->from_m > CAST_WOOD_M || !shown->dress.in_bloom)) {
            put(&look->cast_wood[1], &part);
        }
        const Vec3 stands = vec3_add(middle, seen->origin);
        if (shown->in_water && wood->from_m > CAST_WOOD_M &&
            is_in_water(seen, &edges, stands, half_m)) {
            put(&look->mirrored_wood, &part);
        }
        if (!shown->in_sight || !is_in_sight(&edges, stands, half_m)) {
            continue;
        }
        set_grain(&part, seen->camera);
        put(&look->wood, &part);
        const float far_m = looks_far_m(seen, middle);
        for (int32_t range = 0; range < SIGN_RANGES; range++) {
            part.own.x = in_range(seen, far_m, range);
            if (part.own.x > 0) {
                put(&look->signed_wood[range], &part);
            }
        }
    }
}

static Vec3 bent(const Shown *shown, Vec3 at) {
    const float part = tree_bend_at(shown->tree, at.z);
    return (Vec3){ shown->foot.x + at.x + part * shown->tip_m.x,
                   shown->foot.y + at.y + part * shown->tip_m.y, shown->foot.z + at.z };
}

/* where on the crown it sits against where the light comes from: 1 on the sunny side */
static float faces_light(const Tree *tree, const TreeCloud *cloud, Vec3 to_light) {
    const float half_high_m = 0.5f * (tree->height_m - tree->crown_base_m);
    const float up = (cloud->middle.z - tree->crown_base_m) / half_high_m - 1;
    const Vec3 off = { cloud->out.x, cloud->out.y, up };
    return clampf(0.5f + 0.5f * vec3_dot(off, to_light) / fmaxf(vec3_len(off), 0.7f), 0, 1);
}

static Vec3 bough_aside(const Shown *shown, const TreeCloud *cloud, float time_s) {
    const float own = unit_from_u32(cloud->bough);
    const float omega = BOUGH_RAD_S * lerpf(0.8f, 1.2f, own) / sqrtf(cloud->heavy_m / 0.5f);
    const float turn = omega * time_s + 40 * own;
    /* two swings that do not fit each other: it never does the same twice */
    const float swing = 0.6f * sinf(turn) + 0.4f * sinf(1.62f * turn + 90 * own);
    const float bent_m = BOUGH_BENT_M * shown->blow * tree_swing_at(cloud->out);
    /* a string of flowers trails off with the wind, and a wave runs down it */
    const float trails_m = cloud->hangs_m * shown->blow;
    const float wave = sinf(STRING_RAD_S * time_s - STRING_LAGS * cloud->hangs_m + 40 * own +
                            shown->foot.x);
    const float along_m = bent_m * (1 + BOUGH_SWINGS * swing) +
                          trails_m * (STRING_BENT + STRING_SWINGS * wave);
    return (Vec3){ shown->wind.x * along_m, shown->wind.y * along_m,
                   0.5f * bent_m * BOUGH_SWINGS * sinf(turn + 1.3f) };
}

static float free_of_lens(const TreesSeen *seen, Vec3 at, float radius_m) {
    const Vec3 way = vec3_sub(vec3_add(at, seen->origin), seen->camera->eye);
    return smooth(vec3_len(way) - radius_m, LENS_CLEAR_M, LENS_FREE_M);
}

/* so far from the eye it would be through the usual lens, to look as small */
static float looks_far_m(const TreesSeen *seen, Vec3 at) {
    const Vec3 way = vec3_sub(vec3_add(at, seen->origin), seen->camera->eye);
    return vec3_len(way) * seen->camera->half_view / ORBIT_HALF_VIEW;
}

/* the share of its signs that are those of a range: of all ranges together 1, of two at most */
static float in_range(const TreesSeen *seen, float far_m, int32_t range) {
    return at_least_in(seen, far_m, range) - at_least_in(seen, far_m, range + 1);
}

static float at_least_in(const TreesSeen *seen, float far_m, int32_t range) {
    if (range == 0 || range == SIGN_RANGES) {
        return range == 0;
    }
    const float nearer = lerpf(FAR_LEAST_WORK, 1, seen->far_quality);
    return smooth(far_m, nearer * RANGE_FROM_M[range], nearer * RANGE_ALL_M[range]);
}

/* The letters stay upright, or nearly, whichever way the wood grows. By the pitch the camera has at
 * the usual distance it would be the same: 6 degrees more or less change no bough's kind. */
static void set_grain(TreePart *part, const OrbitView *camera) {
    const Vec3 way = { part->to.x - part->at.x, part->to.y - part->at.y, part->to.z - part->at.z };
    const float x = vec3_dot(way, camera->right), y = vec3_dot(way, camera->up);
    const float lean = remainderf(atan2f(x, y), PI_F);
    TreeGrain grain = GRAIN_UP;
    float straight = 0;
    if (fabsf(lean) > LEVEL_RAD) {
        grain = GRAIN_FLAT;
        straight = copysignf(0.5f * PI_F, lean);
    } else if (fabsf(lean) > UPRIGHT_RAD) {
        grain = lean > 0 ? GRAIN_RIGHT : GRAIN_LEFT;
        straight = copysignf(SLANT_RAD, lean);
    }
    part->own.z = (float)grain;
    part->own.w = clampf(lean - straight, -LETTER_TURN_RAD, LETTER_TURN_RAD);
}

/* a counting sort: clouds of one pattern are drawn at one go */
static void sort_by_pattern(LookTrees *look, const TreesSeen *seen) {
    TreeParts *out = &look->signed_clouds;
    SignRun *runs = look->by_pattern;
    const float blossom = lerpf(BLOSSOM_LEAST_WORK, BLOSSOM_LOOKS_FARTHER, seen->far_quality);
    for (int32_t pass = 0; pass < 2; pass++) { /* count, then place */
        for (int32_t i = 0; i < look->clouds.count + look->far_clouds.count; i++) {
            const int32_t far = i - look->clouds.count;
            TreePart part = far < 0 ? look->clouds.items[i] : look->far_clouds.items[far];
            const Foliage foliage = (Foliage)part.own.z;
            const float far_m = looks_far_m(seen, (Vec3){ part.at.x, part.at.y, part.at.z }) *
                                (foliage >= FOLIAGE_BLOSSOM ? blossom : 1);
            const int32_t pattern = tree_signs_pattern(foliage, part.to.z, part.at.w);
            for (int32_t range = 0; range < SIGN_RANGES; range++) {
                SignRun *run = &runs[pattern * SIGN_RANGES + range];
                const float share = in_range(seen, far_m, range);
                if (share <= 0 || run->first + run->count == out->capacity) {
                    continue;
                }
                if (pass == 1) {
                    part.own.x = share;
                    out->items[run->first + run->count] = part;
                }
                run->count++;
            }
        }
        for (int32_t r = 0, first = 0; r < TREE_SIGN_RUNS && pass == 0; r++) {
            runs[r].first = first;
            first += runs[r].count;
            runs[r].count = 0;
            out->count = first;
        }
    }
}

static void put(TreeParts *parts, const TreePart *part) {
    if (parts->count < parts->capacity) {
        parts->items[parts->count++] = *part;
    }
}

static float smooth(float v, float from, float to) {
    const float t = clampf((v - from) / (to - from), 0, 1);
    return t * t * (3 - 2 * t);
}
