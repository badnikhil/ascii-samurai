/* duel: her fight against the three men, live. The story says what each of them wants, the fight
 * works out what their bodies and blades make of it, and here that becomes the hero, her sword and
 * the three bandits which the picture and the sound know. */
#ifndef DUEL_H
#define DUEL_H
#include "fight_tale.h"
#include "hero_sword.h"

typedef struct {
    bool runs;
    Fight fight;
    FightTale tale;
    Vec2 place, way; /* as it began */
} Duel;

/* she stands at `place`; the men come from `way` */
void duel_begin(Duel *duel, const Terrain *terrain, uint32_t seed, Vec2 place, Vec2 way);
/* One step of it, onto her joints, her sword and the men. */
void duel_step(Duel *duel, const Terrain *terrain, Skeleton *her, HeroSword *sword,
               Bandits *bandits, float dt_s);
Vec3 duel_her_feet(const Duel *duel, const Terrain *terrain);
typedef struct {
    Vec3 at; /* on the ground */
    float yaw_rad, pitch_rad, distance_m;
} DuelView;
/* Where the camera should be: low, the river behind them, the men coming from the right. It is
 * another one only when nobody strikes. */
DuelView duel_view(const Duel *duel, const Terrain *terrain);
uint32_t duel_hash(const Duel *duel);
#endif
