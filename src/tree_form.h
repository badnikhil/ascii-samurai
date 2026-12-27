/* tree_form: what one tree looks like, from its seed: the pieces of its trunk and boughs, and the
 * clouds of needles or leaves they carry. No two trees are alike. Places are metres from the foot
 * of the trunk, in a calm. */
#ifndef TREE_FORM_H
#define TREE_FORM_H
#include <stdbool.h>
#include <stdint.h>

#include "trees.h"

#define TREE_CLOUDS_MAX 660
#define TREE_WOOD_MAX 500

typedef struct { /* a flat cushion */
    Vec3 middle;
    Vec3 out;     /* level, from the trunk to it, in crown radii */
    float half_m; /* half its breadth */
    float light;  /* 0..1: low and inner ones get less of it */
    uint32_t seed;
    uint32_t bough; /* those of one bough swing together, */
    float heavy_m;  /* as slowly as a cloud of this half breadth */
    float hangs_m;  /* on a string so far under its twig: that swings by itself */
    bool on_rim;    /* of a larger one: far off that stands for both */
} TreeCloud;

typedef struct { /* a straight piece, from its thick end to its thin one */
    Vec3 from, to;
    float from_m, to_m; /* radii */
    uint32_t seed;
    int32_t cloud;              /* the one it carries: it swings with that, */
    float from_swing, to_swing; /* so much of its way at each end; the trunk not at all */
} TreeWood;

typedef struct {
    TreeCloud clouds[TREE_CLOUDS_MAX];
    TreeWood wood[TREE_WOOD_MAX];
    int32_t cloud_count, wood_count;
    int32_t left_out; /* pieces without room */
} TreeForm;

/* a cloud of a kind: how deep and how high against its breadth */
typedef struct {
    float deep, high;
} CloudShape;
extern const CloudShape TREE_CLOUD_SHAPE[TREE_KINDS];
/* how much of the swing of its bough a cloud has, by TreeCloud.out */
static inline float tree_swing_at(Vec3 out) {
    return fminf(1.5f * vec3_len(out), 1);
}

void tree_form(const Tree *tree, TreeForm *out);
/* how far a place in a tree goes with its top, 0 at the foot .. 1: it bends like a rod */
static inline float tree_bend_at(const Tree *tree, float up_m) {
    const float share = clampf(up_m / tree->height_m, 0, 1.1f);
    return share * share * (1.5f - 0.5f * share);
}
#endif
