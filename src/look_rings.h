/* look_rings: what touches the water round her, for the field of rings that the card keeps
 * (glr_rings.c). For the picture only: the simulation knows nothing of these waves.
 *
 * Whoever makes a ring calls look_rings_drop once, in the picture in which it happens; everything
 * after that, how it runs out, crosses others and comes back from the bank, is the field's. */
#ifndef LOOK_RINGS_H
#define LOOK_RINGS_H
#include <stdbool.h>
#include <stdint.h>

#include "mat4.h"
#include "vec.h"

#define RINGS_MAX 1024 /* drops in one picture; more are left out */

struct Sim;
struct Leaves;

typedef struct {
    Vec4 drops[RINGS_MAX]; /* place from the picture's origin; how broad, m; how hard */
    int32_t count;
    Vec2 centre;   /* of the field, in the world: she, or where most is going on */
    Vec3 origin;   /* of the picture, in the world */
    bool is_new;   /* nothing of what was before counts */
    uint32_t step; /* what was seen in the last picture */
    uint32_t landed, rung;
    bool stood[2]; /* her feet */
    const Vec3 *rocks; /* KOI_ROCKS of them, in the pond of a garden */
    double at_s;
    float since_s; /* the last picture */
} LookRings;

typedef struct {
    const struct Sim *sim;
    const struct Leaves *leaves; /* NULL: none */
    Vec3 origin;
    double time_s; /* of the simulation at this picture */
} RingsFrom;

/* at: in the world. broad_m: about the size of what falls in, no less than 0.06. push: 1 a foot
 * put down fast or a hard stone, 0.1 a drop of rain; below 0 something comes out. */
void look_rings_drop(LookRings *rings, Vec2 at, float broad_m, float push);
/* What goes through the water lifts it before itself and leaves a hollow behind: bow wave and wake. half_m: half its
 * breadth; push: for this step of the simulation. */
void look_rings_wake(LookRings *rings, Vec2 at, Vec2 ahead, float half_m, float push);
/* Once a picture, before anybody drops anything or moves the field: she, her blade, the rain, the
 * carp, leaves and what else falls in. */
void look_rings_collect(LookRings *rings, const RingsFrom *from);
#endif
