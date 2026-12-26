/* exchange: one exchange of blows, her against the long-haired man. Clips lead both bodies; where
 * he stands is worked out so that steel meets steel in the moment the clips were made for. What is
 * cloth, hair or fallen is moved by what always moves it. It runs by itself. */
#ifndef EXCHANGE_H
#define EXCHANGE_H
#include "bandits.h"
#include "clip_actor.h"
#include "duel.h"

typedef struct {
    bool runs;
    float time_s;         /* by the clock of the clips */
    float stands_still_s; /* time stops for both: so long yet */
    Clip parry, cut;      /* owned: hers, his; both reach MEETS_S together */
    BodyBuild build[2];   /* hers, his */
    ClipActor she, he;
    Vec3 place;     /* on the ground, about where the blades meet */
    float way_rad;  /* she faces */
    bool rings;     /* in this step steel met steel */
    Vec3 met;       /* there */
    float shakes_s; /* since then: it shakes the eye */
} Exchange;

/* Their blades will meet about over `place`, and she looks along way_rad. false: a clip is not
 * there, and it said so. */
MUST_CHECK bool exchange_begin(Exchange *exchange, const Terrain *terrain, Vec2 place,
                               float way_rad);
void exchange_free(Exchange *exchange);
/* one step of it, onto her and the man */
void exchange_step(Exchange *exchange, const Terrain *terrain, const HerParts *her,
                   Bandits *bandits, float dt_s);
DuelView exchange_view(const Exchange *exchange);
#endif
