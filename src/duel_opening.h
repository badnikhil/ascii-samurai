/* duel_opening: how her fight begins. She sits by the river with her eyes shut, her sword in its
 * sheath across her lap. A sword comes flying; she stops it with two fingers, without a look
 * (hero_sit.h), and a ring goes out from it. While the three men come she lets it fall, rises,
 * puts her own into her sash and draws it. From then on she is the one of the fight.
 *
 * It only shows her otherwise: below it the fight goes on as if she had always stood there. */
#ifndef DUEL_OPENING_H
#define DUEL_OPENING_H
#include "fight_tale.h"
#include "hero_cloth.h"
#include "hero_sit.h"
#include "hero_sword.h"

typedef struct { /* of hers, what picture and sound know */
    Skeleton *body;
    HeroSword *sword;
    HeroSit *sit;
    ThrownKatana *thrown;
    HeroCloth *outfit;
} HerParts;

typedef struct {
    bool runs;
    float time_s;
    Skeleton sat;      /* as she sat when she began to rise */
    Sheath lap;        /* her own sword across her lap, against her pelvis */
    KatanaPose let_go; /* the thrown one as it left her fingers */
    float falls_s;     /* so long it falls */
} DuelOpening;

float duel_opening_heading(Vec2 way); /* she does not face the way they come */
/* she has been seated (sim_seat_hero) */
void duel_opening_begin(DuelOpening *opening, HeroSit *sit);
bool duel_opening_they_come(const DuelOpening *opening); /* the fight goes on from now on */
bool duel_opening_is_near(const DuelOpening *opening);   /* the camera shows her alone */
/* One step. `she` is where the fight has her, and that she becomes. */
void duel_opening_step(DuelOpening *opening, const HerParts *her, const Fighter *she,
                       const Terrain *terrain, float dt_s);
/* in this step the steel stopped between her fingers */
bool duel_opening_catches(const DuelOpening *opening, const HeroSit *sit);
/* her trunk and legs between sitting on her heels and standing, `risen` 0 .. 1; not her arms */
void duel_opening_body_between(const Skeleton *sat, const Skeleton *stands, float risen,
                               Skeleton *body);
bool duel_opening_drops(const DuelOpening *opening); /* and in this one it fell to the ground */
#endif
