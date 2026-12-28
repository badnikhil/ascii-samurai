/* hero_cloth: what flows on her: the ponytail and the two tails of its ribbon, the hanging sleeves
 * of her kimono, the ends of her sash and of her scarf and the hakama. It is moved by her joints,
 * whatever moves those, by gravity and by the wind, and lies on her body (hero_body.h). It moves
 * nothing itself.
 */
#ifndef HERO_CLOTH_H
#define HERO_CLOTH_H
#include <stdbool.h>
#include <stdint.h>

#include "cloth.h"
#include "shock.h"
#include "skeleton.h"
#include "terrain.h"
#include "wind.h"

/* the pieces of the cloth, in this order; the sash has two ends, from the knot at her back */
typedef enum {
    OUTFIT_TAIL,
    OUTFIT_RIBBON_LEFT,
    OUTFIT_RIBBON_RIGHT,
    OUTFIT_SLEEVE_LEFT,
    OUTFIT_SLEEVE_RIGHT,
    OUTFIT_SASH_LEFT,
    OUTFIT_SASH_RIGHT,
    OUTFIT_HAKAMA,
    OUTFIT_SCARF_LONG, /* its two ends, from the knot at the back of her neck */
    OUTFIT_SCARF_SHORT,
    OUTFIT_COUNT
} OutfitPart;

typedef struct {
    Cloth cloth;    /* its pieces by OutfitPart */
    Vec3 origin;    /* what its places are counted from: a whole metre near her */
    bool is_seated; /* the hakama lies over her folded legs and on the floor: other pleats lie open
                     */
    float risen;    /* 0 .. 1: so far that has gone over to how it hangs when she stands */
    float floor_m;  /* on what she sits, metres in the world */
    float bed_lower_m; /* so much lower than the ground is the bed she swims over */
    Shock shock;    /* a gust of its own */
    float astride;  /* 0..1: she sits on a horse: it lies over both sides of it */
    bool tail_low;  /* her tail flies up no higher than the brim of her hat */
} HeroCloth;

/* puts everything on and lets it settle in still air */
void hero_cloth_dress(HeroCloth *outfit, const Skeleton *body);
/* the same for one who sits on her heels (hero_sit.h) */
void hero_cloth_dress_seated(HeroCloth *outfit, const Skeleton *body, float floor_m);
/* She gets up: what was cut for sitting goes this share of what is left on its way to what hangs
 * from her when she stands. Once a step, at last with 1. */
void hero_cloth_stand_up(HeroCloth *outfit, float share);
/* the way back: she goes down on her heels on a floor so high */
void hero_cloth_sit_down(HeroCloth *outfit, float share, float floor_m);
/* 0 .. 1: how much of it is as she sits */
static inline float hero_cloth_seated(const HeroCloth *outfit) {
    return outfit->is_seated ? 1 - outfit->risen : 0;
}
/* one step, after that of the body */
void hero_cloth_step(HeroCloth *outfit, const Skeleton *body, const WindField *wind,
                     const Terrain *terrain, float dt_s);
uint32_t hero_cloth_hash(const HeroCloth *outfit);

/* in the world, between the last two steps; 1 is now */
static inline Vec3 hero_cloth_at(const HeroCloth *outfit, int32_t node, float alpha) {
    return vec3_add(outfit->origin,
                    vec3_lerp(outfit->cloth.prev[node], outfit->cloth.pos[node], alpha));
}
#endif
