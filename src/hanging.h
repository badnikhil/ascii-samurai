/* hanging: cloth that hangs in the world and is held there: a split curtain in a doorway, a tall
 * banner on a pole that bends, washing on a rod, the rope of a shrine with its papers. The cloth
 * itself is cloth.h; here is what each thing is cut from and how heavy, what holds it, the wind of
 * a yard, the rain in it, her body, round which it parts, her blade, which cuts it in two, and fire
 * (hanging_burn.h).
 *
 * Only the picture asks for it: nothing here pushes her or is part of the hash. */
#ifndef HANGING_H
#define HANGING_H
#include <stdbool.h>
#include <stdint.h>

#include "cloth.h"
#include "cut.h"
#include "flames.h"
#include "shock.h"
#include "skeleton.h"
#include "terrain.h"
#include "vec.h"
#include "wind.h"

typedef enum {
    HANGING_CURTAIN, /* noren: four breadths of heavy indigo cotton, open between them */
    HANGING_BANNER,  /* nobori: along its pole on one side, and under a short bar that turns */
    HANGING_WASHING, /* a robe with its sleeves on a rod of bamboo, and two towels */
    HANGING_TENT,    /* the side of a tent: three widths of striped sailcloth on a line */
    HANGING_ROPE,    /* of straw, as thick as an arm, with four folded papers */
    HANGING_KINDS
} HangingKind;

typedef struct {
    HangingKind kind;
    Vec3 at;        /* the middle of the rod or of the ends of the rope; of a banner: the foot of
                       its pole */
    float turn_rad; /* of the rod: east 0, north 90 degrees; seen from its front it goes right */
    float half_m;   /* of the rod or the rope */
    float tall_m;   /* of the pole, or of the posts that carry the rod; 0: a house does */
    float floor_m;  /* the height of what is under it: there cut cloth falls */
    float open;     /* 0..1: how much of the wind and the rain gets there */
    uint32_t seed;
} Hanging;

#define HANGING_ROPE_SAG_M 0.24f
#define HANGING_POST_M 0.045f /* of a post or a pole, for whoever walks against it */
#define HANGING_POSTS_AT 0.93f /* of half_m: there the posts under a rod stand */

#define HANGING_THREADS_MAX 8
#define HUNG_HOLES 2

/* One piece of the cloth: a whole breadth, or what a blade left of it. Threads run down the
 * breadth, one for each column of nodes (of a banner: for each row); shares count 0..1 from its
 * upper edge. */
typedef struct {
    int32_t breadth;
    float from[HANGING_THREADS_MAX], to[HANGING_THREADS_MAX];
    float cut_at[HANGING_THREADS_MAX]; /* where the blade is through them so far; below 0: not */
    /* of their lower ends: at 1 one catches; it burns now; fire has been there */
    float heat[HANGING_THREADS_MAX];
    bool burns[HANGING_THREADS_MAX], is_charred[HANGING_THREADS_MAX];
} HungPart;

typedef struct { /* one that moves */
    Hanging what;
    Vec3 origin; /* whole metres near it: all places are counted from there */
    Cloth cloth;
    HungPart parts[CLOTH_PIECES_MAX]; /* of each piece of the cloth */
    Vec2 holes[HUNG_HOLES]; /* of arrows, the newest ones; as hanging_cloth_place */
    int32_t shots;          /* so many went through it */
    float wet;                        /* 0..1 */
    bool burns;                       /* any of it */
    int32_t fire_steps;               /* so long flames have been about */
    /* the end of a banner's pole, off where it stands in still air, and the same a step ago */
    Vec2 tip_m, tip_prev_m, tip_mps;
    float swing_rad, swing_prev_rad, swing_radps; /* of the rope about the line of its ends */
    Vec2 felt_mps;                                /* the wind at its middle, in the last step */
} HungCloth;

typedef struct { /* the end of a thread that burns */
    Vec3 at;       /* in the world */
    uint32_t seed; /* Hanging.seed of its cloth */
} BurningEnd;

typedef struct { /* what it hangs in */
    const WindField *wind;
    const Shock *shock; /* NULL: none */
    const Terrain *land;  /* what was cut off a pole lies on it; NULL: level, at floor_m */
    float wet;            /* 0..1: what stands in the open */
    const Skeleton *body; /* NULL: she is not near */
    bool has_hat;
    const Vec3 *stick;    /* what she wears at her side: both ends a step ago, both now; or NULL */
    const CutSweep *cut;  /* her blade in this step, or NULL: it cuts nothing */
    const Flames *flames; /* or NULL. They need the land */
    const BurningEnd *burning; /* of all cloth near by */
    int32_t burning_count;
} HangingAir;

/* It hangs straight down, and then for so many steps in this wind: what is in the picture at once
 * needs a history, what is far away does not. */
void hanging_wake(HungCloth *hung, const Hanging *what, const HangingAir *air, int32_t steps);
void hanging_step(HungCloth *hung, const HangingAir *air, float dt_s);

/* between the last two steps, from hung->origin */
static inline Vec3 hanging_node_at(const HungCloth *hung, int32_t node, float alpha) {
    return vec3_lerp(hung->cloth.prev[node], hung->cloth.pos[node], alpha);
}
/* the pole of a banner so far up; share of its height */
Vec3 hanging_pole_at(const HungCloth *hung, float share, float alpha);
/* the rope, share 0..1 from its left end */
Vec3 hanging_rope_at(const HungCloth *hung, float share, float alpha);
/* Where a place of a piece lies on the spread-out cloth: metres right of the middle and down from
 * the top, all breadths together, so that a crest goes on from one to the next.
 * share: 0..1 across the piece and down it. */
Vec2 hanging_cloth_place(const HungCloth *hung, int32_t piece, Vec2 share);
typedef struct {
    Vec2 corner_m, size_m; /* its upper left corner as in hanging_cloth_place; wide and long */
} Breadth;
/* the breadth a piece is of */
Breadth hanging_breadth(const HungCloth *hung, int32_t piece);
/* so many nodes a thread of that piece has when all of it is there */
int32_t hanging_nodes_whole(const HungCloth *hung, int32_t piece);
/* the feet of its poles on the ground, from none to two of them */
int32_t hanging_feet(const Hanging *what, Vec2 out[2]);
#endif
