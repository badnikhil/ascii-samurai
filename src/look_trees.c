#include "look_trees.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "look_trees_sight.h"
#include "look_wood.h"

#define CLOUDS_MAX 14000 /* in one list: the thickest forest throws the shadows of 8 500 */
#define WOOD_MAX 7000
#define SEEN_M 75.0f /* from what the camera looks at: past the edge of the widest picture */
/* a shadow is looked for within so far of what the camera looks at: for the sharp map as wide as
 * that is, for the other as far as the picture shows ground, a share of the camera's distance.
 * PERF: with 34 m at any distance 8 500 clouds of the thickest forest were cast, now some 1 500 */
#define CAST_SHARP_M 9.0f
#define CAST_SHARE 0.62f
#define CAST_LOOKS_DOWN 0.74f /* the usual camera: the sine of 48 degrees */
#define CAST_MOST_M 14.0f
#define CAST_WOOD_M 0.055f     /* a thinner twig is not on the wide map, nor in the water */
/* The larger signs of each range come as the smaller ones go. Metres from the eye through the usual
 * lens; through a wide one all looks farther off. PERF: seen level, 7 000 clouds of the forest are
 * in the picture, most of them small, and each corner of a sign takes its light by itself. */
static const float RANGE_FROM_M[SIGN_RANGES] = { 0, 36, 110, 210 };
static const float RANGE_ALL_M[SIGN_RANGES] = { 0, 46, 140, 260 };
/* PERF: flowers are many and pale, and may wear the larger signs sooner, most when time is short;
 * and from here on a coarse ball will do under them */
#define BLOSSOM_LOOKS_FARTHER 2.0f
#define BLOSSOM_LEAST_WORK 3.4f
#define BLOSSOM_MERGES_SOONER 3.0f
#define BLOSSOM_COARSE_M 26.0f
#define CAST_TWIG_M 0.020f /* a cherry in bloom throws no sharp shadow of what is thinner */
#define FAR_LEAST_WORK 0.75f /* at the lowest quality they begin so much nearer; at 0.45 balls on sticks */
/* there the clouds on the rim of a larger one go into it, and it grows by that */
#define MERGED_RANGE SIGNS_FARTHER
#define MERGED_GROWS 0.45f
#define FADES_FROM_M 64.0f /* the last trees grow out of the ground from SEEN_M to here */
/* A cloud swings on its bough, a heavy one more slowly. The wind bends the bough by its pressure,
 * and eddies swing it about that, along the wind and half as far up and down; by eye. */
#define BOUGH_BENT_M 0.30f   /* at BOUGH_FULL_MPS, */
#define BOUGH_FULL_MPS 10.0f /* past that it gives way no more */
#define BOUGH_SWINGS 0.50f   /* of what it is bent */
#define BOUGH_RAD_S 4.2f     /* of a cloud half a metre broad to each side */
/* a bough under all the snow it can hold hangs so much lower at its end, and when that has gone it
 * springs up and swings out; by eye, for a crown of 1.5 m */
#define LADEN_SAGS_M 0.26f
#define SPRINGS_UP_HZ 1.7f
#define SPRINGS_FADE_S 0.50f
#define LONG_AGO_S 1000
#define STRING_RAD_S 2.3f    /* a pendulum of 2 m */
#define SNOW_FRACTION 0.98f /* TreePart.own.z: all the snow of a cloud */
#define STRING_LAGS 0.9f     /* rad for each metre down */
#define STRING_BENT 0.9f     /* metres aside for each metre down, at BOUGH_FULL_MPS */
#define STRING_SWINGS 0.7f
#define LOSES_LEAVES 0.4f    /* of a crown, as it comes down, */
#define LOSES_LEAVES_STEPS 20.0f /* so fast */
#define FLAT_SHARE 0.6f      /* of its height a cloud keeps off the ground it lies on */
#define CHARRED 0.70f        /* so much of the light of its bark is gone; with more its signs are lost */
#define BARK_IN_CROWN 0.45f  /* the light that wood among the leaves gets */
#define UPRIGHT_RAD 0.24f    /* wood that leans more than this wears slanted signs, */
#define LEVEL_RAD 1.15f      /* and more than this flat ones */
#define SLANT_RAD 0.43f      /* of a / in the font */
#define LETTER_TURN_RAD 0.24f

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
    const Felled *felled; /* only this piece of it, or NULL: it stands */
    WoodPose pose;        /* of that piece, from `lies_from` */
    Vec3 lies_from;       /* Wood.origin, from the origin */
    Vec3 whips;
    float full, bare, was_bare, bared_s; /* of its snow, and so long since it was `was_bare` */
    float black, black_to_m; /* from fire, 0..1, up to so high over its foot */
} Shown;

static bool parts_init(TreeParts *parts, int32_t capacity);
static void collect_tree(LookTrees *look, const TreesSeen *seen, int32_t i);
static void collect_felled(LookTrees *look, const TreesSeen *seen, Shown *shown, int32_t i);
static void collect_clouds(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i);
static void collect_wood(LookTrees *look, const TreesSeen *seen, const Shown *shown, int32_t i);
static Vec3 off_ground(const TreesSeen *seen, const Shown *shown, Vec3 at, float keeps_m);
static Vec3 bent(const Shown *shown, Vec3 at);
static float faces_light(const Shown *shown, const TreeCloud *cloud, Vec3 to_light);
static Vec3 bough_aside(const Shown *shown, const TreeCloud *cloud, Vec3 at, float time_s);
static float snow_on_cloud(const Shown *shown, const TreeCloud *cloud);
static float sagged_m(const Shown *shown, const TreeCloud *cloud);
static float in_range(const TreesSeen *seen, float far_m, int32_t range);
static float at_least_in(const TreesSeen *seen, float far_m, int32_t range);
static void set_grain(TreePart *part, const OrbitView *camera);
static void sort_by_pattern(LookTrees *look, const TreesSeen *seen);
static void put(TreeParts *parts, const TreePart *part);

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
    const TreeEdges edges = tree_edges_of(seen);
    /* what was felled lies on any side of its foot */
    const float half_m = tree->is_felled ? tree->height_m : 0.5f * tree->height_m;
    const Vec3 middle = vec3_add(tree->foot, (Vec3){ 0, 0, tree->is_felled ? 0 : half_m });
    const float lies_m = tree->is_felled ? tree->height_m : 0;
    Shown shown = {
        .tree = tree,
        .foot = vec3_sub(tree->foot, seen->origin),
        .in_sight = tree_is_in_sight(&edges, middle, half_m + 1.3f * tree->crown_m),
        .in_water = tree_is_in_water(seen, &edges, middle, half_m + 1.3f * tree->crown_m),
        .casts = { tree_throws_shadow(seen, tree, CAST_SHARP_M + lies_m),
                   tree_throws_shadow(seen, tree, cast_reach_m(seen->camera) + lies_m) },
    };
    if (!shown.in_sight && !shown.in_water && !shown.casts[0] && !shown.casts[1]) {
        return;
    }
    shown.tip_m = vec2_lerp(sway->prev_tip_m, sway->tip_m, seen->alpha);
    shown.dress = tree_dress(tree, seen->day_of_year);
    const float far_m = tree_looks_far_m(seen, vec3_sub(middle, seen->origin));
    const float sooner = shown.dress.in_bloom ? lerpf(BLOSSOM_MERGES_SOONER, 1, seen->far_quality) : 1;
    shown.merged = at_least_in(seen, sooner * far_m, MERGED_RANGE);
    shown.grown = 1 - smoothf(FADES_FROM_M, SEEN_M,
                              hypotf(tree->foot.x - seen->about.x, tree->foot.y - seen->about.y));
    const Vec2 wind =
        seen->wind ? wind_at_ref(seen->wind, tree->foot.x, tree->foot.y) : (Vec2){ 0, 0 };
    const float share = vec2_len(wind) / BOUGH_FULL_MPS;
    shown.wind = vec2_scale(wind, 1 / fmaxf(vec2_len(wind), 1e-3f));
    shown.blow = fminf(share * share, 1);
    shown.bared_s = LONG_AGO_S;
    if (seen->snow && snow_lies(seen->snow)) {
        const TreeSnow *on = &seen->on_trees->all[i];
        shown.full = snow_trees_full(seen->snow);
        shown.bare = snow_trees_bare(on, seen->snow);
        shown.was_bare = on->was_bare;
        if (on->step > 0) {
            const float steps = (float)(seen->on_trees->step - on->step) + seen->alpha;
            shown.bared_s = steps * SIM_DT_S;
        }
    }
    if (tree->is_felled) {
        collect_felled(look, seen, &shown, i);
    } else {
        collect_clouds(look, seen, &shown, i);
        collect_wood(look, seen, &shown, i);
    }
}

/* each piece of it where it is by now */
static void collect_felled(LookTrees *look, const TreesSeen *seen, Shown *shown, int32_t i) {
    const float leaves = shown->dress.leaves;
    shown->lies_from = vec3_sub(seen->wood->origin, seen->origin);
    for (int32_t p = 0; p < wood_count(seen->wood); p++) {
        const WoodPiece *piece = &seen->wood->pieces[p];
        if (piece->face_count > 0 && piece->tree.is_there && piece->tree.number == i) {
            const float landed = smoothf(0, LOSES_LEAVES_STEPS, (float)piece->tree.landed_steps);
            shown->felled = &piece->tree;
            shown->pose = look_wood_pose(piece, seen->alpha);
            shown->whips = vec3_lerp(piece->tree.was_whips, piece->tree.whips, seen->alpha);
            shown->dress.leaves = leaves * (1 - LOSES_LEAVES * landed) * (1 - piece->fire.burnt);
            shown->black = piece->fire.charred, shown->black_to_m = piece->is_fast ? piece->fire.up_m : INFINITY;
            collect_clouds(look, seen, shown, i);
            collect_wood(look, seen, shown, i);
        }
    }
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
    const TreeEdges edges = tree_edges_of(seen);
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
        if (shown->felled && !felled_has(shown->felled, felled_root(shown->tree, cloud))) {
            continue;
        }
        const float own = unit_from_u32(cloud->seed);
        const Vec3 hangs = bent(shown, cloud->middle);
        const Vec3 at = off_ground(seen, shown,
                                   vec3_add(hangs, bough_aside(shown, cloud, hangs, seen->time_s)),
                                   FLAT_SHARE * shape.high * cloud->half_m);
        /* PERF: every cloud of its own goes as the leaves fall, not all of them a little */
        const float left = smoothf(0, 1, shown->dress.leaves * 1.3f - 0.3f * own);
        const float half_m = cloud->half_m * size * left * tree_free_of_lens(seen, at, cloud->half_m);
        if (half_m < 0.05f) {
            continue;
        }
        const float side = vec3_dot(cloud->out, seen->camera->right);
        const TreePart part = { { at.x, at.y, at.z, half_m },
                                { shape.deep, shape.high, side,
                                  faces_light(shown, cloud, seen->to_light) },
                                { rgb.x, rgb.y, rgb.z, cloud->light },
                                { 1, own,
                                  (float)foliage + SNOW_FRACTION * snow_on_cloud(shown, cloud),
                                  shown->blow } };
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
        if (shown->in_water && tree_is_in_water(seen, &edges, stands, half_m)) {
            put(&look->mirrored_clouds, &part);
        }
        if (shown->in_sight && tree_is_in_sight(&edges, stands, half_m)) {
            const bool is_coarse =
                shown->merged > 0 ||
                (shown->dress.in_bloom && tree_looks_far_m(seen, at) > BLOSSOM_COARSE_M);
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
    const TreeEdges edges = tree_edges_of(seen);
    const Vec3 rgb = BARK[shown->tree->kind];
    for (int32_t w = shapes->first_wood[i]; w < shapes->first_wood[i + 1]; w++) {
        TreeWood piece = shapes->wood[w];
        const TreeWood *wood = &piece;
        const TreeCloud *carries = &shapes->clouds[shapes->first_cloud[i] + wood->cloud];
        Vec3 slant = { 0, 0, 0 };
        if (shown->felled) {
            const bool is_left = tree_wood_is_trunk(wood)
                                     ? felled_clip(shown->felled, &piece, &slant)
                                     : felled_has(shown->felled, felled_root(shown->tree, carries));
            if (!is_left) {
                continue;
            }
            slant = body_axes_vector(&shown->pose.axes, slant);
        }
        /* PERF: a bough far off is less than a pixel thick, and there are ten to a tree */
        const float kept = wood->to_swing > 0 ? 1 - shown->merged : 1;
        if (kept <= 0) {
            continue;
        }
        Vec3 from = bent(shown, wood->from), to = bent(shown, wood->to);
        if (wood->to_swing > 0 && carries < &shapes->clouds[shapes->first_cloud[i + 1]]) {
            const Vec3 aside = bough_aside(shown, carries, to, seen->time_s);
            from = vec3_add(from, vec3_scale(aside, wood->from_swing));
            to = vec3_add(to, vec3_scale(aside, wood->to_swing));
            from = off_ground(seen, shown, from, wood->from_m);
            to = off_ground(seen, shown, to, wood->to_m);
        }
        const Vec3 middle = vec3_lerp(from, to, 0.5f);
        const float half_m = 0.5f * vec3_len(vec3_sub(to, from)) + wood->from_m;
        const float thick = kept * shown->grown * tree_free_of_lens(seen, middle, half_m);
        if (thick <= 0) {
            continue;
        }
        const float light = wood->to.z > shown->tree->crown_base_m ? BARK_IN_CROWN : 1;
        const float bark = 1 - CHARRED * shown->black * (wood->from.z < shown->black_to_m);
        TreePart part = { { from.x, from.y, from.z, wood->from_m * thick },
                          { to.x, to.y, to.z, wood->to_m * thick },
                          { bark * rgb.x, bark * rgb.y, bark * rgb.z, light },
                          { slant.x, unit_from_u32(wood->seed), slant.y, slant.z } };
        const bool is_twig = shown->dress.in_bloom && wood->from_m < CAST_TWIG_M;
        if (shown->casts[0] && !is_twig && is_on_sharp_map(seen, middle, half_m)) {
            put(&look->cast_wood[0], &part);
        }
        if (shown->casts[1] && (wood->from_m > CAST_WOOD_M || !shown->dress.in_bloom)) {
            put(&look->cast_wood[1], &part);
        }
        const Vec3 stands = vec3_add(middle, seen->origin);
        if (shown->in_water && wood->from_m > CAST_WOOD_M &&
            tree_is_in_water(seen, &edges, stands, half_m)) {
            put(&look->mirrored_wood, &part);
        }
        if (!shown->in_sight || !tree_is_in_sight(&edges, stands, half_m)) {
            continue;
        }
        put(&look->wood, &part);
        set_grain(&part, seen->camera);
        const float far_m = tree_looks_far_m(seen, middle);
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
    at = vec3_add(at, (Vec3){ part * shown->tip_m.x, part * shown->tip_m.y, 0 });
    if (!shown->felled) {
        return vec3_add(shown->foot, at);
    }
    return vec3_add(shown->lies_from,
                    look_wood_posed(&shown->pose, vec3_add(shown->felled->foot, at)));
}

/* what fell is pressed flat where it lies on the ground */
static Vec3 off_ground(const TreesSeen *seen, const Shown *shown, Vec3 at, float keeps_m) {
    if (shown->felled) {
        const float ground_m =
            terrain_height(seen->terrain, at.x + seen->origin.x, at.y + seen->origin.y);
        at.z = fmaxf(at.z, ground_m - seen->origin.z + keeps_m);
    }
    return at;
}

/* where on the crown it sits against where the light comes from: 1 on the sunny side */
static float faces_light(const Shown *shown, const TreeCloud *cloud, Vec3 to_light) {
    const Tree *tree = shown->tree;
    const float half_high_m = 0.5f * (tree->height_m - tree->crown_base_m);
    const float up = (cloud->middle.z - tree->crown_base_m) / half_high_m - 1;
    Vec3 off = { cloud->out.x, cloud->out.y, up };
    off = shown->felled ? body_axes_vector(&shown->pose.axes, off) : off;
    return clampf(0.5f + 0.5f * vec3_dot(off, to_light) / fmaxf(vec3_len(off), 0.7f), 0, 1);
}

static Vec3 bough_aside(const Shown *shown, const TreeCloud *cloud, Vec3 at, float time_s) {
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
    const Vec3 aside = { shown->wind.x * along_m, shown->wind.y * along_m,
                         0.5f * bent_m * BOUGH_SWINGS * sinf(turn + 1.3f) -
                             sagged_m(shown, cloud) };
    if (!shown->felled) {
        return aside;
    }
    const Vec3 arm = vec3_sub(vec3_sub(at, shown->lies_from), shown->pose.at);
    return vec3_add(aside, vec3_scale(vec3_cross(shown->whips, arm), tree_swing_at(cloud->out)));
}

static float bough_own(const TreeCloud *cloud) {
    return unit_from_u32(hash_u32(cloud->bough)); /* as snow_trees.c */
}

static float snow_on_cloud(const Shown *shown, const TreeCloud *cloud) {
    return shown->full * snow_on_bough(shown->bare, bough_own(cloud));
}

static float sagged_m(const Shown *shown, const TreeCloud *cloud) {
    const float own = bough_own(cloud), now = snow_on_bough(shown->bare, own);
    const float thrown = shown->bared_s < 6 * SPRINGS_FADE_S
                             ? snow_on_bough(shown->was_bare, own) - now
                             : 0;
    const float swings = thrown * expf(-shown->bared_s / SPRINGS_FADE_S) *
                         cosf(TAU_F * SPRINGS_UP_HZ * shown->bared_s);
    return LADEN_SAGS_M * shown->tree->crown_m / 1.5f * tree_swing_at(cloud->out) * shown->full *
           (now + swings);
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
    return smoothf(nearer * RANGE_FROM_M[range], nearer * RANGE_ALL_M[range], far_m);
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
            const float far_m = tree_looks_far_m(seen, (Vec3){ part.at.x, part.at.y, part.at.z }) *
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
