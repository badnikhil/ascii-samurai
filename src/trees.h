/* trees: every tree of the world as data: where it stands, its kind and its measures, and how far
 * the wind bends it. They are planted once: trees_add for each, or trees_plant for a whole island,
 * then trees_settle, which makes their trunks solid. What one looks like follows from its seed
 * (tree_form.h); nothing here knows a picture. */
#ifndef TREES_H
#define TREES_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "colliders.h"
#include "must_check.h"
#include "vec.h"
#include "village.h"
#include "waterfall.h"
#include "wind.h"

/* a new kind goes to the end */
typedef enum {
    TREE_PINE,    /* black pine: crooked, its needles in flat storeys */
    TREE_CEDAR,   /* straight, tall and narrow */
    TREE_MAPLE,   /* a short trunk that forks, a broad crown in layers */
    TREE_CHERRY,  /* the same, rounder and broader */
    TREE_WEEPING, /* a cherry whose twigs hang to the ground */
    TREE_KINDS
} TreeKind;

typedef struct {
    Vec3 foot; /* the middle of the trunk, on the ground */
    float height_m;
    float trunk_m;      /* its radius at the height of a breast, 1.3 m */
    float crown_m;      /* radius of the crown where it is broadest */
    float crown_base_m; /* how high over the foot the crown begins */
    uint32_t seed;
    int32_t kind; /* TreeKind */
    Vec2 leans_m; /* how far its crown stands aside of its foot; by itself 0 */
    /* what her blade does to it (wood_tree.c) */
    ColliderId solid; /* its trunk, from trees_settle on */
    float paid_j;     /* the energy of all cuts into it */
    float heat;       /* of a fire near by, 0..1: then it catches (wood_tree_burn.c) */
    bool is_felled;   /* it is pieces of Wood now, cut or burning; its place here is empty */
} Tree;

/* The top of a tree as a weight on a spring, by its first way of swinging. */
typedef struct {
    Vec2 tip_m, prev_tip_m, tip_mps; /* how far the top is from where it stands in a calm */
    float stiff_per_s2;              /* square of its angular frequency */
    float damping_per_s;             /* 2 * damping ratio * angular frequency */
    float push_per_m; /* acceleration = this * wind speed squared, up to TREE_STREAMLINES_MPS */
    uint32_t stepped; /* Trees.steps when it was stepped last */
} TreeSway;

#define TREES_SQUARE_M 16.0f
#define TREE_STREAMLINES_MPS 10.0f /* in more wind a crown folds up and its drag grows slower */
#define TREE_CROWN_DRAG 0.35f      /* its drag coefficient */
#define TREES_AWAKE_M 48.0f        /* they swing within so far of where the action is */

typedef struct {
    Tree *items; /* after trees_settle in the order of the squares */
    TreeSway *sway;
    int32_t *first_in_square; /* squares_x * squares_y + 1 of them */
    int32_t count, capacity, squares_x, squares_y;
    int32_t left_out; /* that had no room */
    uint32_t steps;
} Trees;

typedef struct { /* what decides the measures of a tree */
    TreeKind kind;
    float open; /* 0 among others, slender .. 1 alone in a meadow, broad and low */
    uint32_t seed;
} TreeSort;

typedef struct { /* what a kind is like */
    const char *name;
    float low_m, high_m;          /* heights of grown ones */
    float slender;                /* height over diameter, among others */
    float broad;                  /* crown radius against that of the usual relation */
    float base_forest, base_open; /* where the crown begins, of the height */
} TreeKindRow;
extern const TreeKindRow TREE_KIND[TREE_KINDS];

#define TREES_DEFAULT_CAPACITY 8000
MUST_CHECK bool trees_init(Trees *trees, int32_t capacity);
void trees_shutdown(Trees *trees); /* safe on a zeroed one */

Tree tree_grown(TreeSort sort, Vec3 foot);
void trees_add(Trees *trees, const Tree *tree);
/* all over an island, by its kinds of country; not on paths, in water, against the houses, where
 * one looks at the waterfall, or within TREES_HOME_CLEAR_M of home_m */
#define TREES_HOME_CLEAR_M 14.0f
typedef struct {
    uint32_t seed;
    Vec2 home_m;
    const Village *village; /* these two may be NULL */
    const Waterfall *fall;
} TreesPlan;
void trees_plant(Trees *trees, MappedLand land, const TreesPlan *plan);
/* Once after the last one is planted. False when there was no memory or no room for a trunk among
 * the colliders. */
MUST_CHECK bool trees_settle(Trees *trees, Colliders *colliders);

/* the wind on those round centre_m; the others wait as they are */
void trees_step(Trees *trees, const WindField *wind, Vec2 centre_m, float dt_s);
uint32_t trees_hash(const Trees *trees);
/* what its trunk is to a blade */
Timber tree_timber(const Tree *tree);
/* from the side: what the air pushes against */
float tree_crown_m2(const Tree *tree);

typedef struct { /* squares of trees, both ends included */
    int32_t x0, y0, x1, y1;
} TreeSquares;
/* those that hold every tree whose trunk is within reach_m of a place */
TreeSquares trees_squares(const Trees *trees, Vec2 centre_m, float reach_m);
#endif
