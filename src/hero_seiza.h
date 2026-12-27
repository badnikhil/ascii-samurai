/* hero_seiza: she goes down on her heels and gets up again, in her own time: her sword comes out of
 * her sash in its sheath, her knees fold under her, she lays it down at her right and puts her hands
 * on her thighs. Her hat goes to the floor at her left. Up it is the same way back. While she sits
 * hero_sit.h has her. How her trunk and legs go down and up is recorded (hero_walk.h).
 *
 * In a step: after her gait and her sword, before her clothes. */
#ifndef HERO_SEIZA_H
#define HERO_SEIZA_H
#include "hero_cloth.h"
#include "hero_sit.h"
#include "hero_sword.h"
#include "hero_walk.h"
#include "terrain.h"

typedef struct {
    bool is_on, goes_up;
    bool has_hat; /* she takes it off with her left hand and puts it on again */
    float down; /* 0 on her feet .. 1 sits */
    Vec3 worn_mouth, worn_way; /* her sheath as it left her sash, against her pelvis */
} HeroSeiza;

typedef struct { /* what of hers it moves */
    Skeleton *body;
    HeroSword *sword;
    HeroSit *sit;
    ThrownKatana *thrown;
    HeroCloth *outfit;
    const HeroWalk *recorded; /* NULL: straight from the one posture to the other */
    const Terrain *terrain;
} SeizaHer;

/* so far ahead of the place she sits on she stands before it and afterwards */
#define SEIZA_STANDS_AHEAD_M 0.10f
void hero_seiza_down(HeroSeiza *seiza, HeroSit *sit, Vec3 at, float heading_rad, bool has_hat);
void hero_seiza_rise(HeroSeiza *seiza);
bool hero_seiza_is_settled(const HeroSeiza *seiza); /* she sits and nothing moves her */
void hero_seiza_step(HeroSeiza *seiza, const SeizaHer *her, float dt_s);
uint32_t hero_seiza_hash(const HeroSeiza *seiza);
#endif
