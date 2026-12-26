#include "look_trees.h"

#include <math.h>
#include <stdio.h>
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
#define SHADOW_LONGEST_M 60.0f /* and no farther from the tree that throws it */
/* the large signs of far clouds come as the small ones go; metres from the eye */
#define FAR_FROM_M 27.0f
#define FAR_ALL_M 34.0f
#define FAR_LEAST_WORK 0.6f /* at the lowest quality they begin so much nearer */
/* A crown does not close round the lens: what comes nearer than this shrinks away. */
#define LENS_CLEAR_M 1.2f
#define LENS_FREE_M 3.5f
/* A cloud swings on its bough, a heavy one more slowly. The wind bends the bough by its pressure,
 * and eddies swing it about that, along the wind and half as far up and down; by eye. */
#define BOUGH_BENT_M 0.30f   /* at BOUGH_FULL_MPS, */
#define BOUGH_FULL_MPS 10.0f /* past that it gives way no more */
#define BOUGH_SWINGS 0.50f   /* of what it is bent */
#define BOUGH_RAD_S 4.2f     /* of a cloud half a metre broad to each side */
#define BARK_IN_CROWN 0.45f /* the light that wood among the leaves gets */
#define UPRIGHT_RAD 0.24f   /* wood that leans more than this wears slanted signs, */
#define LEVEL_RAD 1.15f     /* and more than this flat ones */
#define SLANT_RAD 0.43f     /* of a / in the font */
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
    Vec2 wind;  /* its way */
    float blow; /* its pressure against that at BOUGH_FULL_MPS, 0..1 */
    bool in_sight, casts[TREE_SHADOW_MAPS];
} Shown;

static bool shapes_make(TreeShapes *shapes, const Trees *trees);
static void shapes_free(TreeShapes *shapes);
static bool parts_init(TreeParts *parts, int32_t capacity);
static Edges edges_of(const TreesSeen *seen);
static bool is_in_sight(const Edges *edges, Vec3 middle, float radius_m);
static bool throws_shadow(const TreesSeen *seen, const Tree *tree, float reach_m);
static void collect_tree(LookTrees *look, const TreesSeen *seen, int32_t i);
static void collect_clouds(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i);
static void collect_wood(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i);
static Vec3 bent(const Shown *shown, Vec3 at);
static Vec3 bough_aside(const Shown *shown, const TreeCloud *cloud, float time_s);
static float free_of_lens(const TreesSeen *seen, Vec3 at, float radius_m);
static float far_share(const TreesSeen *seen, Vec3 at);
static void set_grain(TreePart *part, const OrbitView *camera);
static void sort_by_pattern(LookTrees *look, const TreesSeen *seen);
static void put(TreeParts *parts, const TreePart *part);
static float smooth(float v, float from, float to);

bool look_trees_init(LookTrees *look) {
    memset(look, 0, sizeof *look);
    if (parts_init(&look->clouds, CLOUDS_MAX) && parts_init(&look->cast_clouds[0], CLOUDS_MAX) &&
        parts_init(&look->cast_clouds[1], CLOUDS_MAX) &&
        parts_init(&look->signed_clouds, 2 * CLOUDS_MAX) && parts_init(&look->wood, WOOD_MAX) &&
        parts_init(&look->cast_wood[0], WOOD_MAX) && parts_init(&look->cast_wood[1], WOOD_MAX) &&
        parts_init(&look->signed_wood[SIGNS_NEAR], WOOD_MAX) &&
        parts_init(&look->signed_wood[SIGNS_FAR], WOOD_MAX)) {
        return true;
    }
    look_trees_shutdown(look);
    return false;
}

void look_trees_shutdown(LookTrees *look) {
    TreeParts *const all[] = { &look->clouds,
                               &look->wood,
                               &look->cast_clouds[0],
                               &look->cast_clouds[1],
                               &look->cast_wood[0],
                               &look->cast_wood[1],
                               &look->signed_clouds,
                               &look->signed_wood[SIGNS_NEAR],
                               &look->signed_wood[SIGNS_FAR] };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        free(all[i]->items);
    }
    shapes_free(&look->shapes);
    memset(look, 0, sizeof *look);
}

static bool parts_init(TreeParts *parts, int32_t capacity) {
    *parts = (TreeParts){ malloc((size_t)capacity * sizeof *parts->items), 0, capacity };
    return parts->items != NULL;
}

void look_trees_collect(LookTrees *look, const TreesSeen *seen) {
    TreeShapes *shapes = &look->shapes;
    const Trees *trees = seen->trees;
    look->clouds.count = look->wood.count = 0;
    for (int32_t map = 0; map < TREE_SHADOW_MAPS; map++) {
        look->cast_clouds[map].count = look->cast_wood[map].count = 0;
    }
    look->signed_wood[SIGNS_NEAR].count = look->signed_wood[SIGNS_FAR].count = 0;
    look->signed_clouds.count = 0;
    memset(look->by_pattern, 0, sizeof look->by_pattern);
    if (shapes->made_from != trees->items || shapes->made_count != trees->count) {
        if (!shapes_make(shapes, trees)) { /* then there are none in the picture */
            return;
        }
    }
    const Vec2 about = { seen->about.x, seen->about.y };
    const TreeSquares near = trees_squares(trees, about, SEEN_M);
    for (int32_t y = near.y0; y <= near.y1 && near.x0 <= near.x1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; i < first[near.x1 + 1]; i++) {
            collect_tree(look, seen, i);
        }
    }
    sort_by_pattern(look, seen);
}

/* ponytail: the shapes of all trees at once, some 20 MB for an island; keep only those of the
 * squares round her when an island has ten times as many. */
static bool shapes_make(TreeShapes *shapes, const Trees *trees) {
    shapes_free(shapes);
    TreeForm *form = malloc(sizeof *form);
    const size_t firsts = (size_t)trees->count + 1;
    shapes->first_cloud = malloc(firsts * sizeof *shapes->first_cloud);
    shapes->first_wood = malloc(firsts * sizeof *shapes->first_wood);
    bool ok = form && shapes->first_cloud && shapes->first_wood;
    int32_t clouds = 0, wood = 0, room_clouds = 0, room_wood = 0;
    for (int32_t i = 0; ok && i < trees->count; i++) {
        tree_form(&trees->items[i], form);
        if (clouds + form->cloud_count > room_clouds) {
            room_clouds = 2 * room_clouds + TREE_CLOUDS_MAX;
            TreeCloud *more = realloc(shapes->clouds, (size_t)room_clouds * sizeof *more);
            shapes->clouds = more ? more : shapes->clouds;
            ok = more != NULL;
        }
        if (ok && wood + form->wood_count > room_wood) {
            room_wood = 2 * room_wood + TREE_WOOD_MAX;
            TreeWood *more = realloc(shapes->wood, (size_t)room_wood * sizeof *more);
            shapes->wood = more ? more : shapes->wood;
            ok = more != NULL;
        }
        if (ok) {
            memcpy(&shapes->clouds[clouds], form->clouds,
                   (size_t)form->cloud_count * sizeof form->clouds[0]);
            memcpy(&shapes->wood[wood], form->wood,
                   (size_t)form->wood_count * sizeof form->wood[0]);
            shapes->first_cloud[i] = clouds;
            shapes->first_wood[i] = wood;
            clouds += form->cloud_count;
            wood += form->wood_count;
        }
    }
    free(form);
    if (!ok) {
        fprintf(stderr, "look: no memory for the shapes of %d trees\n", trees->count);
        shapes_free(shapes);
        return false;
    }
    shapes->first_cloud[trees->count] = clouds;
    shapes->first_wood[trees->count] = wood;
    shapes->made_from = trees->items;
    shapes->made_count = trees->count;
    return true;
}

static void shapes_free(TreeShapes *shapes) {
    free(shapes->first_cloud);
    free(shapes->first_wood);
    free(shapes->clouds);
    free(shapes->wood);
    *shapes = (TreeShapes){ 0 };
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
        .casts = { throws_shadow(seen, tree, CAST_SHARP_M),
                   throws_shadow(seen, tree, CAST_SHARE * seen->camera->far_m) },
    };
    if (!shown.in_sight && !shown.casts[0] && !shown.casts[1]) {
        return;
    }
    shown.tip_m = vec2_lerp(sway->prev_tip_m, sway->tip_m, seen->alpha);
    shown.dress = tree_dress(tree, seen->day_of_year);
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

static void collect_clouds(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i) {
    const TreeShapes *shapes = &look->shapes;
    const Edges edges = edges_of(seen);
    const CloudShape shape = TREE_CLOUD_SHAPE[shown->tree->kind];
    const Vec3 rgb = shown->dress.colour;
    if (shown->dress.leaves <= 0) {
        return;
    }
    for (int32_t c = shapes->first_cloud[i]; c < shapes->first_cloud[i + 1]; c++) {
        const TreeCloud *cloud = &shapes->clouds[c];
        const float own = unit_from_u32(cloud->seed);
        const Vec3 at =
            vec3_add(bent(shown, cloud->middle), bough_aside(shown, cloud, seen->time_s));
        /* PERF: every cloud of its own goes as the leaves fall, not all of them a little */
        const float left = smooth(shown->dress.leaves * 1.3f - 0.3f * own, 0, 1);
        const float half_m = cloud->half_m * left * free_of_lens(seen, at, cloud->half_m);
        if (half_m < 0.05f) {
            continue;
        }
        const float side = vec3_dot(cloud->out, seen->camera->right);
        const TreePart part = { { at.x, at.y, at.z, half_m },
                                { shape.deep, shape.high, side, 0 },
                                { rgb.x, rgb.y, rgb.z, cloud->light },
                                { 1, own, (float)shown->tree->kind, shown->blow } };
        for (int32_t map = 0; map < TREE_SHADOW_MAPS; map++) {
            if (shown->casts[map]) {
                put(&look->cast_clouds[map], &part);
            }
        }
        if (shown->in_sight && is_in_sight(&edges, vec3_add(at, seen->origin), half_m)) {
            put(&look->clouds, &part);
        }
    }
}

static void collect_wood(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i) {
    static const Vec3 BARK[TREE_KINDS] = { { 0.46f, 0.31f, 0.36f },
                                           { 0.52f, 0.27f, 0.19f },
                                           { 0.40f, 0.36f, 0.34f },
                                           { 0.44f, 0.31f, 0.33f } };
    const TreeShapes *shapes = &look->shapes;
    const Edges edges = edges_of(seen);
    const Vec3 rgb = BARK[shown->tree->kind];
    for (int32_t w = shapes->first_wood[i]; w < shapes->first_wood[i + 1]; w++) {
        const TreeWood *wood = &shapes->wood[w];
        const Vec3 from = bent(shown, wood->from), to = bent(shown, wood->to);
        const Vec3 middle = vec3_lerp(from, to, 0.5f);
        const float half_m = 0.5f * vec3_len(vec3_sub(to, from)) + wood->from_m;
        const float thick = free_of_lens(seen, middle, half_m);
        if (thick <= 0) {
            continue;
        }
        const float light = wood->to.z > shown->tree->crown_base_m ? BARK_IN_CROWN : 1;
        TreePart part = { { from.x, from.y, from.z, wood->from_m * thick },
                          { to.x, to.y, to.z, wood->to_m * thick },
                          { rgb.x, rgb.y, rgb.z, light },
                          { 1, unit_from_u32(wood->seed), 0, 0 } };
        for (int32_t map = 0; map < TREE_SHADOW_MAPS; map++) {
            if (shown->casts[map]) {
                put(&look->cast_wood[map], &part);
            }
        }
        if (!shown->in_sight || !is_in_sight(&edges, vec3_add(middle, seen->origin), half_m)) {
            continue;
        }
        set_grain(&part, seen->camera);
        put(&look->wood, &part);
        const float far = far_share(seen, middle);
        part.own.x = 1 - far;
        if (far < 1) {
            put(&look->signed_wood[SIGNS_NEAR], &part);
        }
        part.own.x = far;
        if (far > 0) {
            put(&look->signed_wood[SIGNS_FAR], &part);
        }
    }
}

static Vec3 bent(const Shown *shown, Vec3 at) {
    const float part = tree_bend_at(shown->tree, at.z);
    return (Vec3){ shown->foot.x + at.x + part * shown->tip_m.x,
                   shown->foot.y + at.y + part * shown->tip_m.y, shown->foot.z + at.z };
}

static Vec3 bough_aside(const Shown *shown, const TreeCloud *cloud, float time_s) {
    const float own = unit_from_u32(cloud->seed);
    const float omega = BOUGH_RAD_S * lerpf(0.8f, 1.2f, own) / sqrtf(cloud->half_m / 0.5f);
    const float turn = omega * time_s + 40 * own;
    /* two swings that do not fit each other: it never does the same twice */
    const float swing = 0.6f * sinf(turn) + 0.4f * sinf(1.62f * turn + 90 * own);
    const float bent_m = BOUGH_BENT_M * shown->blow * fminf(vec3_len(cloud->out) * 1.5f, 1);
    const float along_m = bent_m * (1 + BOUGH_SWINGS * swing);
    return (Vec3){ shown->wind.x * along_m, shown->wind.y * along_m,
                   0.5f * bent_m * BOUGH_SWINGS * sinf(turn + 1.3f) };
}

static float free_of_lens(const TreesSeen *seen, Vec3 at, float radius_m) {
    const Vec3 way = vec3_sub(vec3_add(at, seen->origin), seen->camera->eye);
    return smooth(vec3_len(way) - radius_m, LENS_CLEAR_M, LENS_FREE_M);
}

static float far_share(const TreesSeen *seen, Vec3 at) {
    const Vec3 way = vec3_sub(vec3_add(at, seen->origin), seen->camera->eye);
    const float nearer = lerpf(FAR_LEAST_WORK, 1, seen->far_quality);
    return smooth(vec3_len(way), nearer * FAR_FROM_M, nearer * FAR_ALL_M);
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
    static const Foliage WEARS[TREE_KINDS] = { FOLIAGE_PINE, FOLIAGE_CEDAR, FOLIAGE_MAPLE,
                                               FOLIAGE_CHERRY };
    TreeParts *out = &look->signed_clouds;
    SignRun *runs = look->by_pattern;
    for (int32_t pass = 0; pass < 2; pass++) { /* count, then place */
        for (int32_t i = 0; i < look->clouds.count; i++) {
            TreePart part = look->clouds.items[i];
            const Foliage foliage = WEARS[(int32_t)part.own.z];
            const int32_t pattern = tree_signs_pattern(foliage, part.to.z, part.at.w);
            const float far = far_share(seen, (Vec3){ part.at.x, part.at.y, part.at.z });
            const float shares[SIGN_RANGES] = { 1 - far, far };
            for (int32_t range = 0; range < SIGN_RANGES; range++) {
                SignRun *run = &runs[pattern * SIGN_RANGES + range];
                if (shares[range] <= 0) {
                    continue;
                }
                if (pass == 1) {
                    part.own.x = shares[range];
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

TreeDress tree_dress(const Tree *tree, int32_t day_of_year) {
    static const Vec3 PINE = { 0.16f, 0.72f, 0.58f }, CEDAR = { 0.52f, 0.68f, 0.18f },
                      MAPLE = { 0.50f, 0.86f, 0.20f }, MAPLE_RED = { 1.30f, 0.20f, 0.06f },
                      CHERRY = { 0.40f, 0.74f, 0.30f }, CHERRY_RUST = { 0.95f, 0.40f, 0.10f },
                      BLOSSOM = { 1.05f, 0.62f, 0.78f };
    const float shade = lerpf(0.82f, 1.15f, hash_unit(3, 0, tree->seed));
    /* no two turn on the same day */
    const float day = (float)day_of_year + 14 * (hash_unit(4, 0, tree->seed) - 0.5f);
    TreeDress dress = { PINE, 1 };
    switch ((TreeKind)tree->kind) {
    case TREE_PINE:
    case TREE_KINDS: break;
    case TREE_CEDAR: dress.colour = CEDAR; break;
    case TREE_MAPLE: /* in the south of Japan red about the 20th of November, day 324 */
        dress.colour = vec3_lerp(MAPLE, MAPLE_RED, smooth(day, 296, 322));
        dress.leaves = day < 200 ? smooth(day, 88, 112) : 1 - smooth(day, 334, 352);
        break;
    case TREE_CHERRY: /* in bloom about the 5th of April, day 95, before its leaves */
        dress.colour = vec3_lerp(vec3_lerp(BLOSSOM, CHERRY, smooth(day, 101, 112)), CHERRY_RUST,
                                 smooth(day, 285, 312));
        dress.leaves = day < 200 ? smooth(day, 80, 92) : 1 - smooth(day, 318, 336);
        break;
    }
    dress.colour = vec3_scale(dress.colour, shade);
    return dress;
}

static float smooth(float v, float from, float to) {
    const float t = clampf((v - from) / (to - from), 0, 1);
    return t * t * (3 - 2 * t);
}
