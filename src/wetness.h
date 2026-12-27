/* wetness: how wet the rain has made her and whatever stands in the open. Cloth, wood and thatch
 * soak it up slowly and hold it for long; steel, stone, tile and her hat only carry a film. The
 * ground has a wetness of its own (puddles.h), and so has what she wades through (hero_swim.h).
 * Only the picture reads it. */
#ifndef WETNESS_H
#define WETNESS_H
#include <stdbool.h>

#include "atmosphere.h"

typedef struct { /* 0 dry .. 1 as wet as it gets */
    float soft, hard;
} Wet;

typedef struct {
    Wet hers, open;
    float top_m; /* so high up from her soles she is wet: she dries from the top */
    bool has_begun;
} Wetness;

/* on_her_mm_h: the rain that reaches her, 0 under a roof; hours: on the calendar, dt_s: in play */
void wetness_step(Wetness *w, const Atmosphere *air, float on_her_mm_h, float hours, float dt_s);
#endif
