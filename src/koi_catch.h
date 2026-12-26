/* koi_catch: her hand and the koi. A fish darts off from what moves fast near it: a hand in the
 * water, one over it, a shadow that falls on it, a step it feels through the ground. Between that
 * and its start lies the time its nerves and its bend take, and only a hand that has closed on it by
 * then has it. In the hand it beats now and then, and slips out when it pulls harder than wet
 * fingers hold: the heavy ones nearly always.
 *
 * events[] is for whoever makes it heard or seen: count goes up by one each time. */
#ifndef KOI_CATCH_H
#define KOI_CATCH_H
#include "hero_gait.h"
#include "hero_kneel.h"
#include "koi.h"

typedef enum {
    CATCH_HAND_IN, /* her hand goes through the surface, either way */
    CATCH_CLOSED,  /* it closed on nothing */
    CATCH_CAUGHT,
    CATCH_BEATS, /* the fish, in her hand */
    CATCH_SLIPPED,
    CATCH_SPLASH, /* it fell back */
    CATCH_FREED,  /* she let it go */
    CATCH_DRIP,
    CATCH_EVENTS
} CatchEventKind;

typedef struct {
    uint32_t count;
    Vec3 at;
    float hard; /* 1: as hard as they come */
} CatchEvent;

#define CATCH_WATER_DROPS 32
typedef struct {
    Vec3 at, vel_mps;
    float size_m; /* 0: none */
} WaterDrop;

typedef enum { CATCH_NONE, CATCH_IN_HAND, CATCH_FALLS } CatchHold;

typedef struct {
    CatchHold hold;
    int32_t which; /* of the fish, while there is a hold */
    float held_s;
    float fits;                   /* 0..1: how well the hand has it */
    float along_m;                /* from its middle to the hand, towards the nose */
    Vec3 at, prev_at;             /* its middle */
    Vec3 nose, prev_nose;         /* unit: the way it points */
    Vec3 vel_mps;                 /* while it falls */
    float rests_s, beats_s;       /* until it beats again; of the present beats, so much is left */
    float pull;                   /* of the present beats, 0..1 */
    float startle_s[KOI_MAX];     /* above 0: it has noticed and starts so much later */
    Vec2 startled_by[KOI_MAX];
    float wet;                    /* her hand, 0..1 */
    bool was_in_water, has_prev;
    bool stood[SIDE_COUNT];       /* her feet */
    Vec3 prev_head;
    WaterDrop drops[CATCH_WATER_DROPS];
    uint32_t dropped;
    CatchEvent events[CATCH_EVENTS];
    Rng rng;
} KoiCatch;

typedef struct { /* borrowed for a step */
    const HeroKneel *kneel;
    const HeroGait *gait;
    Vec2 her_mps;
    const SkyLight *sky;
    bool sinks; /* the key is held: what she carries goes back into the water */
} CatchAround;

void koi_catch_init(KoiCatch *hand, uint32_t seed);
/* before koi_step, after her body's; nothing without a pond */
void koi_catch_step(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s);
/* how much of a stir a thing makes that goes so fast so far away: above 1 a fish starts */
float koi_stir_felt(float speed_mps, float far_m);
float koi_mass_kg(float length_m);
uint32_t koi_catch_hash(const KoiCatch *hand);
#endif
