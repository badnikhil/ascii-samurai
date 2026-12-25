/* bandit_parts: what the files that draw a bandit share: pipes round his limbs whose signs lie by
 * their measures at rest, so that no letter moves in the cloth when he does. Only for bandit_*.c.
 */
#ifndef BANDIT_PARTS_H
#define BANDIT_PARTS_H
#include "bandits.h"
#include "hero_body.h"
#include "solid_mesh.h"

typedef enum { /* stuff.glsl reads these as well; the villagers have 64 to 79 */
               BANDIT_SKIN = 80,
               BANDIT_FACE,
               BANDIT_HAIR,
               BANDIT_COAT, /* the thrower's, charcoal */
               BANDIT_BLUE, /* blue-black: trousers, the quick one's jacket */
               BANDIT_RUST, /* the heavy one's */
               BANDIT_WRAP, /* bound round wrists and shins */
               BANDIT_BELT,
               BANDIT_CLOTH, /* over the face */
               BANDIT_MASK,  /* iron, a wolf's jaw */
               BANDIT_STEEL,
               BANDIT_IRON,    /* guards */
               BANDIT_GRIP,    /* the wrapped hilt */
               BANDIT_LACQUER, /* sheaths */
               BANDIT_LINING,  /* what is seen inside: black */
               BANDIT_STUFFS_END
} BanditStuff;

#define BANDIT_FIRST_PART 128 /* hers and the leaf of the film are below */
#define BANDIT_PARTS_EACH 42
#define TAIL_COLS 28 /* the most columns of a net */
#define HOOPS_MAX 28
/* NetCut.mark: what is painted by its place */
#define BANDIT_MARK_TRUNK 4
#define BANDIT_MARK_NECK 6
#define BANDIT_MARK_ROUGH 8 /* a cropped head, a scar */

typedef struct {
    SolidMesh *mesh;
    const Bandit *man;
    BodyPose pose;
    Vec3 origin;
    float alpha, size; /* times her measures */
    int32_t part;      /* of the next form */
} BanditFigure;

typedef struct {   /* one ring of a pipe */
    Vec3 at, side; /* side: roughly the way to its column 0; the front is a quarter further */
    Vec2 half_m;   /* that way and across */
} Hoop;

typedef struct { /* what makes the three different; shares and times are of her measures */
    BanditStuff shirt, trousers, collar, belt;
    float trunk, arm, leg;      /* how thick */
    float sleeve_end, sleeve_m; /* share of the arm from shoulder 0 over elbow 1 to wrist 2; its
                                   half width there */
    float wrap_from, wrap_to;   /* of the forearm, 1 .. 2 */
    float tails, torn;          /* the skirts of the coat: share of the leg; how ragged */
    float belt_m;               /* half its height */
} Dress;

typedef struct {            /* a limb: its three joints and which way is where round each bone */
    Vec3 joint[3], side[2]; /* unit, across the bone */
} Limb;

typedef struct { /* a net with its measures at rest */
    int32_t rows, cols;
    BanditStuff stuff;
    float long_m, round_m;
    float mark; /* added to MeshVertex.place.y */
} NetCut;

void bandit_net(BanditFigure *f, const NetCut *cut, const Vec3 *points);
void bandit_pipe(BanditFigure *f, const NetCut *cut, const Hoop *hoops);
/* `v`, which goes with a limb that lay along `from`, when that lies along `to` (both unit) */
Vec3 bandit_turned(Vec3 v, Vec3 from, Vec3 to);

/* forward, left and up, in her measures: from the neck, from the pelvis, from the head */
Vec3 bandit_on_chest(const BanditFigure *f, Vec3 at);
Vec3 bandit_on_hips(const BanditFigure *f, Vec3 at);
Vec3 bandit_on_head(const BanditFigure *f, Vec3 at);
/* how far the ends in that direction round him are off, between the nearest two that are known */
Vec3 bandit_swung(const BanditFigure *f, Swing which, float ahead, float left);

Limb bandit_leg_of(const BanditFigure *f, int32_t side);
Vec3 bandit_limb_at(const Limb *limb, float share); /* 0 its beginning, 1 the bend, 2 its end */

/* bandit_coat.c: the skirts of the coat, from the belt over his legs */
void bandit_tails(BanditFigure *f, const Dress *dress);
/* bandit_head.c: neck, face, hair, hood and mask */
void bandit_head(BanditFigure *f);
/* bandit_arms.c: his swords, sheaths and hands */
void bandit_swords(BanditFigure *f);
/* returns where the wrist is that belongs to the hand as drawn */
Vec3 bandit_hand(BanditFigure *f, int32_t side);
#endif
