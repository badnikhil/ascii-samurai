/* look_hanging: the cloth that hangs near her (hanging.h) in the 3D picture. It knows where
 * something hangs, in the set of a scene and in a village; moves the few that are near, a step for
 * each step of the sim; and has a mesh made of them (look_hanging_mesh.h), on which hanging.glsl
 * writes the letters. */
#ifndef LOOK_HANGING_H
#define LOOK_HANGING_H
#include <stdbool.h>
#include <stdint.h>

#include "hanging.h"
#include "look_scraps.h"
#include "look_set.h"
#include "must_check.h"
#include "village.h"

#define HUNG_MAX (VILLAGE_HANGINGS_MAX + LOOK_SET_HANGINGS)
#define HANGINGS_AWAKE_MAX 12 /* they move; what else hangs is too far away to be seen */

struct LookScene;
struct LookFrom;
struct LookSet;

typedef enum { /* what a part is made of: the same numbers as in hanging.glsl */
               HUNG_INDIGO,
               HUNG_MADDER, /* the red of the banners */
               HUNG_ROBE,
               HUNG_TOWEL,
               HUNG_PAPER,
               HUNG_CANE,
               HUNG_STRAW,
               HUNG_WOOD,
               HUNG_SAIL,
               HUNG_DROP, /* of water, on its way down from a hem */
               HUNG_SCRAP /* black, of cloth that burnt: look_scraps.h */
} HungStuff;

typedef struct { /* as the shader reads it */
    Vec3 pos, normal;
    Vec2 place_m; /* on the whole cloth, across from its middle and down; round a pole and along */
    Vec2 edge_m;  /* to the left edge of this piece, and to its upper one */
    Vec2 size_m;  /* of this piece */
    /* metres to the edge that fire has left; and how much fire: below 1 it is out, 0 there was none */
    Vec2 burnt;
    Vec2 holes[HUNG_HOLES]; /* of the whole thing, as place_m */
    uint8_t stuff, wet, own; /* own: a number of the thing */
    uint8_t far_m;           /* of the thing from the eye */
} HungVertex;

typedef struct {
    Hanging all[HUNG_MAX];
    int32_t count;
    HungCloth *awake;                  /* owned, HANGINGS_AWAKE_MAX */
    int32_t which[HANGINGS_AWAKE_MAX]; /* of `all`; -1: this place is free */
    HungVertex *vertices;              /* owned */
    uint32_t *indices;                 /* owned */
    int32_t vertex_count, index_count;
    Vec3 her_joints[JOINT_COUNT], her_sheath[2]; /* at the last step seen here */
    bool has_steps, had_her;
    Scraps scraps;
    uint32_t passed; /* of Arrows.passed */
    uint32_t step;
    /* whose things `all` are */
    void (*of_dress)(struct LookSet *set);
    uint32_t of_village;
} LookHangings;

MUST_CHECK bool look_hangings_init(LookHangings *hangings);
void look_hangings_free(LookHangings *hangings);
bool look_hangings_burn(const LookHangings *hangings); /* any of them, as last collected */
/* after the set and the village are there */
void look_hangings_collect(struct LookScene *look, const struct LookFrom *from);
#endif
