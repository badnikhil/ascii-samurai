/* fight_world: how the world answers her power. Nothing of its own moves here: a ring of air
 * (shock.h) bends the grass and runs over the river, a wide low cut tears the grass where she went
 * faster than eyes, and dust is that of whoever falls. Only the cracks in the ground are new, and
 * they stay.
 *
 * One call a step, after the grass has been stepped; the rest is in the sign. */
#ifndef FIGHT_WORLD_H
#define FIGHT_WORLD_H
#include "bandits.h"
#include "clippings.h"
#include "fight_tale.h"
#include "grass.h"
#include "shock.h"
#include "terrain.h"

#define CRACKS_MAX 3
#define WORLD_DUST_MAX 24

typedef struct {
    Vec3 at; /* on the ground */
    float hard, age_s;
} WorldCrack;

typedef struct {
    Shock ring;                   /* the newest one; whoever draws or wears it copies it */
    bool carries;                 /* it fades slowly and goes over the river */
    WorldCrack crack[CRACKS_MAX]; /* a new one replaces the oldest */
    int32_t cracks;
    BanditKnock dust[WORLD_DUST_MAX];
    int32_t dusts;
} FightWorld;

typedef struct {
    Grass *grass;
    Clippings *clippings;
    const Terrain *terrain;
} WorldParts;

/* `sign`: of this step, or SIGN_NONE */
void fight_world_step(FightWorld *world, const WorldParts *parts, const TaleSign *sign, float dt_s);
uint32_t fight_world_hash(const FightWorld *world);
#endif
