/* shock: a hard blow stopped at once sends a ring of air out from it: one gust that runs away over
 * grass, cloth and water. Taste, not physics: the blade that is stopped has 270 J, and real air
 * would hardly notice. */
#ifndef SHOCK_H
#define SHOCK_H
#include <stdbool.h>

#include "vec.h"

#define SHOCK_MPS 13.0f      /* how fast the ring runs, slow enough to be seen */
#define SHOCK_WIND_MPS 12.0f /* the wind in it where it begins */
#define SHOCK_WIDE_M 0.55f
#define SHOCK_DRAGS 2.2f
#define SHOCK_NEAR_M 0.9f
#define SHOCK_FADES_S 0.45f
#define SHOCK_LASTS_S 1.6f

typedef struct {
    bool is_on;
    Vec3 at;
    Vec2 along; /* unit: the way the blow went; near by the air goes that way too */
    float age_s;
    float hard; /* 1 as hard as a blade that was stopped dead */
} Shock;

/* 0..1: how strong it still is */
static inline float shock_left(const Shock *shock) {
    return shock->is_on ? shock->hard * expf(-shock->age_s / SHOCK_FADES_S) : 0;
}

/* the wind that it adds there, over the ground and away from its middle */
static inline Vec2 shock_wind(const Shock *shock, Vec2 at) {
    const Vec2 off = { at.x - shock->at.x, at.y - shock->at.y };
    const float far_m = vec2_len(off), behind_m = SHOCK_MPS * shock->age_s + 0.15f - far_m;
    /* a steep front and a longer tail */
    const float wide_m = behind_m < 0 ? 0.4f * SHOCK_WIDE_M : 1.6f * SHOCK_WIDE_M;
    const float front = (behind_m / wide_m) * (behind_m / wide_m);
    if (front > 9) { /* e^-9: a breath of 1 mm/s */
        return (Vec2){ 0, 0 };
    }
    const float share = expf(-front);
    const float drags = SHOCK_DRAGS * expf(-far_m / SHOCK_NEAR_M);
    const Vec2 way =
        vec2_add(vec2_scale(off, 1 / fmaxf(far_m, 0.05f)), vec2_scale(shock->along, drags));
    return vec2_scale(way, SHOCK_WIND_MPS * share * shock_left(shock) / fmaxf(vec2_len(way), 0.1f));
}
#endif
