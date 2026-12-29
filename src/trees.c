#include "trees.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

#define BREAST_HEIGHT_FORMULA_CM 100.0f
/* Crown radius from the trunk's diameter in cm: 0.12 d^0.8 m, and `broad` for the kind. */
#define CROWN_PER_CM 0.12f
#define CROWN_POWER 0.8f
#define OPEN_SLENDER 0.72f /* a tree in the open is thicker for its height, */
#define OPEN_HEIGHT 0.85f  /* lower */
#define OPEN_BROADER 1.20f /* and broader */
#define SCATTER 0.12f      /* of height to diameter, from tree to tree */

/* The first frequency of 602 conifers: 0.0766 + 3.12 d / h^2 Hz, d in cm and h in m (Moore and
 * Maguire 2004, as quoted by later papers). */
#define SWAY_HZ 0.0766f
#define SWAY_HZ_PER_CM_M2 3.12f
#define DAMPING_RATIO 0.09f /* a tree in leaf (Jackson and others 2019: 8.6 % in summer) */
/* What swings with the top: half the stem, a quarter for its bending and as much for the crown. */
#define STEM_KG_M3 900.0f /* green wood */
#define STEM_FORM 0.5f    /* the stem against a cylinder */
#define MOVING_PART 0.5f
#define CROWN_FILL 0.6f /* of the rectangle round a crown */
#define LEVER 0.7f            /* the wind pushes at that part of the height, not at the top */
#define FOOT_IN_GROUND_M 0.6f /* of its collider: the ground may slope */
#define SOLID_UP_TO 0.85f     /* of the height: above that a trunk is thin */

/* Air-dry wood, kg per cubic metre, from memory. */
static const float DRY_KG_M3[TREE_KINDS] = { 500, 380, 650, 600, 600 };

const TreeKindRow TREE_KIND[TREE_KINDS] = {
    [TREE_PINE] = { "black pine", 8.0f, 12.5f, 48, 1.45f, 0.42f, 0.30f },
    [TREE_CEDAR] = { "cedar", 11.0f, 16.0f, 52, 1.10f, 0.30f, 0.12f },
    [TREE_MAPLE] = { "maple", 6.0f, 9.0f, 40, 1.90f, 0.40f, 0.28f },
    [TREE_CHERRY] = { "cherry", 7.0f, 10.0f, 38, 1.80f, 0.38f, 0.28f },
    [TREE_WEEPING] = { "weeping cherry", 6.0f, 8.5f, 38, 1.60f, 0.40f, 0.30f },
};

static TreeSway sway_of(const Tree *tree);
static Vec2 pushed_by(const TreeSway *sway, Vec2 wind_mps);
static bool sort_into_squares(Trees *trees);
static int32_t square_of(const Trees *trees, Vec2 at);

bool trees_init(Trees *trees, int32_t capacity) {
    *trees = (Trees){ .capacity = capacity, .steps = 1 }; /* so none counts as stepped before */
    trees->items = malloc((size_t)capacity * sizeof *trees->items);
    trees->sway = calloc((size_t)capacity, sizeof *trees->sway);
    if (!trees->items || !trees->sway) {
        fprintf(stderr, "trees: cannot allocate room for %d\n", capacity);
        trees_shutdown(trees);
        return false;
    }
    return true;
}

void trees_shutdown(Trees *trees) {
    free(trees->items);
    free(trees->sway);
    free(trees->first_in_square);
    *trees = (Trees){ 0 };
}

Tree tree_grown(TreeSort sort, Vec3 foot) {
    const TreeKindRow *row = &TREE_KIND[sort.kind];
    const float tall = hash_unit(1, 0, sort.seed), thick = 2 * hash_unit(2, 0, sort.seed) - 1;
    const float height_m = lerpf(row->low_m, row->high_m, tall) * lerpf(1, OPEN_HEIGHT, sort.open);
    const float slender = row->slender * lerpf(1, OPEN_SLENDER, sort.open) * (1 + SCATTER * thick);
    const float across_m = height_m / slender;
    return (Tree){
        .foot = foot,
        .height_m = height_m,
        .trunk_m = across_m / 2,
        .crown_m = CROWN_PER_CM * powf(across_m * BREAST_HEIGHT_FORMULA_CM, CROWN_POWER) *
                   row->broad * lerpf(1, OPEN_BROADER, sort.open),
        .crown_base_m = height_m * lerpf(row->base_forest, row->base_open, sort.open),
        .seed = sort.seed,
        .kind = sort.kind,
    };
}

void trees_add(Trees *trees, const Tree *tree) {
    if (trees->count == trees->capacity) {
        trees->left_out++;
        return;
    }
    trees->items[trees->count++] = *tree;
}

bool trees_settle(Trees *trees, Colliders *colliders) {
    if (!sort_into_squares(trees)) {
        fprintf(stderr, "trees: out of memory\n");
        return false;
    }
    for (int32_t i = 0; i < trees->count; i++) {
        Tree *tree = &trees->items[i];
        trees->sway[i] = sway_of(tree);
        const Vec3 foot = vec3_sub(tree->foot, (Vec3){ 0, 0, FOOT_IN_GROUND_M });
        const Shape trunk =
            shape_post(foot, tree->trunk_m, SOLID_UP_TO * tree->height_m + FOOT_IN_GROUND_M);
        const Timber timber = tree_timber(tree);
        SurfaceProps bark = surface_of_timber(&timber);
        bark.is_trunk = true;
        tree->solid = colliders_add(colliders, &trunk, &bark);
        if (tree->solid == COLLIDER_NONE) {
            fprintf(stderr, "trees: no room for the trunk of tree %d of %d\n", i, trees->count);
            return false;
        }
    }
    return true;
}

/* Green wood is heavy with water, which a blade does not have to tear. */
Timber tree_timber(const Tree *tree) {
    return (Timber){ .share = DRY_KG_M3[tree->kind] / STEM_KG_M3,
                     .kg_per_m3 = STEM_KG_M3,
                     .thick_m = 2 * tree->trunk_m };
}

float tree_crown_m2(const Tree *tree) {
    return CROWN_FILL * 2 * tree->crown_m * (tree->height_m - tree->crown_base_m);
}

static TreeSway sway_of(const Tree *tree) {
    const float across_cm = 2 * tree->trunk_m * BREAST_HEIGHT_FORMULA_CM, h = tree->height_m;
    const float omega = 2 * PI_F * (SWAY_HZ + SWAY_HZ_PER_CM_M2 * across_cm / (h * h));
    const float stem_kg = STEM_KG_M3 * STEM_FORM * PI_F * tree->trunk_m * tree->trunk_m * h;
    return (TreeSway){
        .stiff_per_s2 = omega * omega,
        .damping_per_s = 2 * DAMPING_RATIO * omega,
        .push_per_m =
            LEVER * 0.5f * AIR_DENSITY_KGM3 * TREE_CROWN_DRAG * tree_crown_m2(tree) /
            (MOVING_PART * stem_kg),
    };
}

/* a counting sort */
static bool sort_into_squares(Trees *trees) {
    Vec2 far = { 0, 0 };
    for (int32_t i = 0; i < trees->count; i++) {
        far.x = fmaxf(far.x, trees->items[i].foot.x);
        far.y = fmaxf(far.y, trees->items[i].foot.y);
    }
    trees->squares_x = (int32_t)(far.x / TREES_SQUARE_M) + 1;
    trees->squares_y = (int32_t)(far.y / TREES_SQUARE_M) + 1;
    const int32_t squares = trees->squares_x * trees->squares_y;
    free(trees->first_in_square);
    trees->first_in_square = calloc((size_t)squares + 1, sizeof *trees->first_in_square);
    Tree *sorted = malloc(((size_t)trees->count + 1) * sizeof *sorted);
    if (!trees->first_in_square || !sorted) {
        free(sorted);
        trees->squares_x = trees->squares_y = 0;
        return false;
    }
    int32_t *next = trees->first_in_square;
    for (int32_t i = 0; i < trees->count; i++) {
        const Vec3 foot = trees->items[i].foot;
        next[square_of(trees, (Vec2){ foot.x, foot.y }) + 1]++;
    }
    for (int32_t s = 0; s < squares; s++) {
        next[s + 1] += next[s];
    }
    for (int32_t i = trees->count - 1; i >= 0; i--) { /* backwards, each run from its end */
        const Vec3 foot = trees->items[i].foot;
        sorted[--next[square_of(trees, (Vec2){ foot.x, foot.y }) + 1]] = trees->items[i];
    }
    /* now next[s + 1] is where square s begins */
    memmove(next, next + 1, (size_t)squares * sizeof *next);
    next[squares] = trees->count;
    memcpy(trees->items, sorted, (size_t)trees->count * sizeof *sorted);
    free(sorted);
    return true;
}

static int32_t square_of(const Trees *trees, Vec2 at) {
    const int32_t x = (int32_t)(fmaxf(at.x, 0) / TREES_SQUARE_M);
    const int32_t y = (int32_t)(fmaxf(at.y, 0) / TREES_SQUARE_M);
    return x + y * trees->squares_x;
}

TreeSquares trees_squares(const Trees *trees, Vec2 centre_m, float reach_m) {
    const float per_m = 1 / TREES_SQUARE_M;
    const int32_t x0 = floor_to_i32((centre_m.x - reach_m) * per_m);
    const int32_t y0 = floor_to_i32((centre_m.y - reach_m) * per_m);
    const int32_t x1 = floor_to_i32((centre_m.x + reach_m) * per_m);
    const int32_t y1 = floor_to_i32((centre_m.y + reach_m) * per_m);
    return (TreeSquares){ x0 > 0 ? x0 : 0, y0 > 0 ? y0 : 0,
                          x1 < trees->squares_x ? x1 : trees->squares_x - 1,
                          y1 < trees->squares_y ? y1 : trees->squares_y - 1 };
}

/* Semi-implicit Euler: the stiffest tree swings at some 1.5 Hz, omega * dt is 0.16. One that comes
 * within reach begins as far bent as the wind holds it. */
void trees_step(Trees *trees, const WindField *wind, Vec2 centre_m, float dt_s) {
    trees->steps++;
    const TreeSquares near = trees_squares(trees, centre_m, TREES_AWAKE_M);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; near.x0 <= near.x1 && i < first[near.x1 + 1]; i++) {
            TreeSway *s = &trees->sway[i];
            const Vec3 foot = trees->items[i].foot;
            /* one that was felled swings on until it is straight */
            const Vec2 push = trees->items[i].is_felled
                                  ? (Vec2){ 0, 0 }
                                  : pushed_by(s, wind_at_ref(wind, foot.x, foot.y));
            const bool was_awake = s->stepped + 1 == trees->steps;
            s->stepped = trees->steps;
            if (!was_awake) {
                s->tip_m = s->prev_tip_m = vec2_scale(push, 1 / s->stiff_per_s2);
                s->tip_mps = (Vec2){ 0, 0 };
                continue;
            }
            const Vec2 pull = vec2_add(vec2_scale(s->tip_m, s->stiff_per_s2),
                                       vec2_scale(s->tip_mps, s->damping_per_s));
            s->prev_tip_m = s->tip_m;
            s->tip_mps = vec2_add(s->tip_mps, vec2_scale(vec2_sub(push, pull), dt_s));
            s->tip_m = vec2_add(s->tip_m, vec2_scale(s->tip_mps, dt_s));
        }
    }
}

/* Drag grows with the square of the wind, and past TREE_STREAMLINES_MPS with its power 1.3. */
static Vec2 pushed_by(const TreeSway *sway, Vec2 wind_mps) {
    const float mps = vec2_len(wind_mps);
    const float folded = mps > TREE_STREAMLINES_MPS ? powf(mps / TREE_STREAMLINES_MPS, -0.7f) : 1;
    return vec2_scale(wind_mps, sway->push_per_m * mps * folded);
}

uint32_t trees_hash(const Trees *trees) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &trees->count, sizeof trees->count);
    hash = fnv1a_bytes(hash, &trees->steps, sizeof trees->steps);
    for (int32_t i = 0; i < trees->count; i++) {
        const Tree *t = &trees->items[i];
        const TreeSway *s = &trees->sway[i];
        const float state[] = { t->foot.x,  t->foot.y,    t->foot.z,       t->height_m,
                                t->trunk_m, t->crown_m,   t->crown_base_m, s->tip_m.x,
                                s->tip_m.y, s->tip_mps.x, s->tip_mps.y };
        const uint32_t whole[] = { t->seed, (uint32_t)t->kind, s->stepped };
        hash = fnv1a_bytes(hash, state, sizeof state);
        hash = fnv1a_bytes(hash, whole, sizeof whole);
        if (t->paid_j > 0) {
            hash = fnv1a_bytes(hash, &t->paid_j, sizeof t->paid_j);
        }
    }
    return hash;
}
