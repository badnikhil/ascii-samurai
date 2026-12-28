/* felled: what a piece of wood holds of a felled tree: the trunk and the crown between the cuts. The
 * boughs carry most of its weight, the air holds them, and it comes to rest on them. */
#ifndef FELLED_H
#define FELLED_H
#include "tree_form.h"

#define FELLED_CUTS_MAX 6
#define FELLED_BOUGHS_MAX 48
#define FELLED_TRUNK_MAX 12 /* a pine has 9 */

typedef struct { /* all p with dot(out, p) = off_m */
    Vec3 out;    /* unit */
    float off_m;
} Plane;
static inline float plane_over(const Plane *plane, Vec3 p) {
    return vec3_dot(plane->out, p) - plane->off_m;
}

typedef struct {
    Vec3 at;   /* the middle of its leaves, */
    Vec3 root; /* and where on the trunk it belongs to: it goes with that */
    float kg, leaves_m2, half_m;
    float holds_m; /* its twigs keep it so high off the ground; less once they were bent */
} FelledBough;

typedef struct { /* all places are along the axes of the piece, from its middle */
    bool is_there; /* false: the piece is no part of a tree */
    int32_t number; /* of Trees.items */
    Vec3 foot;      /* of the tree */
    Plane cuts[FELLED_CUTS_MAX]; /* measured from the foot: it is under all of them */
    int32_t cut_count;
    FelledBough boughs[FELLED_BOUGHS_MAX];
    int32_t bough_count;
    TreeWood trunk[FELLED_TRUNK_MAX]; /* what is left of it; measured from the foot, as the cuts */
    int32_t trunk_count;
    Vec3 notch_at; /* where a blade stuck in it, from the foot, */
    float notch_j; /* and what it had paid by then */
    int32_t landed_steps; /* since its crown hit the ground; 0: it has not */
    float hits_mps;       /* of the hardest bough in this step, and where, from Wood.origin */
    Vec3 hits_at;
    /* Only for the eye: the crown lags behind the trunk and swings on when that stops. A turning,
     * rad and rad/s, along the axes of the world. */
    Vec3 whips, was_whips, whip_rate;
} Felled;

/* the whole tree, uncut, its foot in the middle of the piece */
void felled_begin(Felled *out, const Tree *tree, int32_t number, const TreeForm *form);
/* what of `from` is on one side of a new cut: 1 over it, -1 under it. `cut` is measured from the
 * middle of the piece. */
void felled_part(Felled *out, const Felled *from, const Plane *cut, float side);
/* the middle of the piece is there now */
void felled_move_middle(Felled *felled, Vec3 middle);

/* a place on a cut face, along the axes of the piece: was it the last blow that made this one? */
bool felled_is_last_cut(const Felled *felled, Vec3 at);

/* For the picture; places from the foot of the tree. Where on the trunk a cloud belongs to. */
Vec3 felled_root(const Tree *tree, const TreeCloud *cloud);
bool felled_has(const Felled *felled, Vec3 root);
/* Takes off what the cuts have taken; false: nothing is left. Then its thick end is the one that was
 * cut, and that is as aslant as this: a place so far aside of its middle lies dot(aside, slant)
 * farther along it. */
bool felled_clip(const Felled *felled, TreeWood *trunk, Vec3 *out_slant);
static inline bool tree_wood_is_trunk(const TreeWood *wood) {
    return wood->from_swing == 0 && wood->to_swing == 0;
}
#endif
