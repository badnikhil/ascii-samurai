/* duel: her fight against the three men, live. The story says what each of them wants, the fight
 * works out what their bodies and blades make of it, and here that becomes the hero, her sword and
 * the three bandits which the picture and the sound know. */
#ifndef DUEL_H
#define DUEL_H
#include "duel_opening.h"
#include "fight_tale.h"
#include "hero_sword.h"

typedef struct {
    bool runs;
    DuelOpening opening;
    Fight fight;
    FightTale tale;
    Vec2 place, way;              /* as it began */
    float chin_rad, chin_was_rad; /* her head goes back so far, now and a step before */
    double lost_s;                /* so much later it is for the world, whose time she has slowed */
} Duel;

/* she stands at `place`; the men come from `way` */
void duel_begin(Duel *duel, const Terrain *terrain, uint32_t seed, Vec2 place, Vec2 way);
/* One step of it, onto her and the men. */
void duel_step(Duel *duel, const Terrain *terrain, const HerParts *her, Bandits *bandits,
               float dt_s);
/* of a step, what her clothes feel of it: they float while she holds the time */
float duel_cloth_s(const Duel *duel, float dt_s);
Vec3 duel_her_feet(const Duel *duel, const Terrain *terrain);
typedef struct {
    Vec3 at; /* on the ground */
    float yaw_rad, pitch_rad, distance_m;
    float per_s; /* it goes there in some 4 / per_s seconds */
} DuelView;
/* Where the camera should be: near for the blows, wide while somebody flies, once into her face. It
 * goes from one place to the next between the blows. */
DuelView duel_view(const Duel *duel, const Terrain *terrain);
uint32_t duel_hash(const Duel *duel);
#endif
