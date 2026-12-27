#include "wetness.h"

#include <math.h>

/* so much rain makes it as wet as it gets; by eye */
#define SOFT_TAKES_MM 4.0f
#define HARD_TAKES_MM 0.3f
/* and so long it takes to dry, in play */
#define SOFT_DRIES_S 70.0f
#define HARD_DRIES_S 22.0f
#define DRIZZLE_MM_H 0.4f /* less than this dries as fast as it falls */
#define HELD_SINCE_H 0.17f /* a rain held at the start is ten minutes old, as in puddles.c */

#define HERS_TALL_M 2.0f    /* her hat too */
#define WETS_UP_MPS 0.6f /* so fast the wet comes up again when it rains anew */

static void wet_or_dry(Wet *wet, float rain_mm, float dt_s) {
    if (rain_mm > 0) {
        wet->soft = fminf(wet->soft + rain_mm / SOFT_TAKES_MM, 1);
        wet->hard = fminf(wet->hard + rain_mm / HARD_TAKES_MM, 1);
    } else {
        wet->soft = fmaxf(wet->soft - dt_s / SOFT_DRIES_S, 0);
        wet->hard = fmaxf(wet->hard - dt_s / HARD_DRIES_S, 0);
    }
}

void wetness_step(Wetness *w, const Atmosphere *air, float on_her_mm_h, float hours, float dt_s) {
    const float falls_mm_h = air->rain_rate_mm_h * atmosphere_melted(air);
    const float open_mm_h = falls_mm_h > DRIZZLE_MM_H ? falls_mm_h : 0;
    const float hers_mm_h = on_her_mm_h > DRIZZLE_MM_H ? on_her_mm_h : 0;
    if (!w->has_begun) {
        w->has_begun = true;
        wet_or_dry(&w->open, air->is_held ? open_mm_h * HELD_SINCE_H : 0, 0);
    }
    wet_or_dry(&w->open, open_mm_h * hours, dt_s);
    wet_or_dry(&w->hers, hers_mm_h * hours, dt_s);
    w->top_m = hers_mm_h > 0 ? fminf(w->top_m + WETS_UP_MPS * dt_s, HERS_TALL_M)
                               : fminf(w->top_m, HERS_TALL_M * w->hers.soft);
}
