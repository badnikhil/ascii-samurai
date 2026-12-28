/* hero_shy: what heat and rain make her do by herself: before flames she holds her left sleeve up
 * between them and her face and keeps her eyes on them; when the first drops of rain fall she looks
 * up. What a take or a key asks of her head goes first.
 *
 * In a step: _look before the gait, _reach after the sword; _feel later, for the next step. */
#ifndef HERO_SHY_H
#define HERO_SHY_H
#include "grass_fire.h"
#include "hero_gait.h"

typedef struct {
    float heat;        /* as GrassFireHeat.strong */
    Vec3 fire;         /* where the middle of it is, as far as she feels it */
    float sleeve;      /* 0 her arm is her own .. 1 before her face */
    float looks_up_s;  /* so long she still looks up into the rain */
    float minds_s;     /* and so long she still stays as she is */
    bool was_raining, calls;
    bool leads_gaze;   /* the gaze of the gait is hers, not a take's */
} HeroShy;

/* may: she stands on her feet and nothing else has her hands; calls: she looks up at her raised
 * blade; her: the ground under her */
void hero_shy_feel(HeroShy *shy, GrassFireHeat heat, float rain_mm_h, bool may, bool calls,
                   Vec3 her, float dt_s);
/* to the sky, for a moment: it opens */
void hero_shy_look_up(HeroShy *shy);
void hero_shy_look(HeroShy *shy, HeroGait *gait);
/* returns how far her left hand is busy with it, 0..1 */
float hero_shy_reach(const HeroShy *shy, Skeleton *body);
/* she has something to mind, and does not go back to her guard */
bool hero_shy_minds(const HeroShy *shy);
#endif
