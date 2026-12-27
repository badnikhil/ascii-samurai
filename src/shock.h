/* shock: a hard blow stopped at once sends a ring of air out from it: one gust that runs away over
 * grass, cloth and water. Taste, not physics: the blade that is stopped has 270 J, and real air
 * would hardly notice. */
#ifndef SHOCK_H
#define SHOCK_H
#include <stdbool.h>

#include "vec.h"

#define SHOCK_MPS 13.0f              /* how fast the ring runs, slow enough to be seen */
#define SHOCK_WIND_MPS 12.0f         /* the wind in it where it begins */
#define SHOCK_FRONT_M (0.4f * 0.55f) /* steep before the ring, longer behind it */
#define SHOCK_TAIL_M (1.6f * 0.55f)
#define SHOCK_FELT 3.0f /* so many times that width to both sides */
#define SHOCK_SPARE_M 0.01f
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
    Vec2 runs;  /* it goes out from the whole way from `at` to there, not from one point; or 0 */
} Shock;

/* 0..1: how strong it still is */
static inline float shock_left(const Shock *shock) {
    return shock->is_on ? shock->hard * expf(-shock->age_s / SHOCK_FADES_S) : 0;
}

/* from the nearest point that it goes out from */
static inline Vec2 shock_off(const Shock *shock, Vec2 at) {
    const Vec2 off = { at.x - shock->at.x, at.y - shock->at.y };
    const float long_sq = fmaxf(vec2_dot(shock->runs, shock->runs), 1e-6f);
    const float share = clampf(vec2_dot(off, shock->runs) / long_sq, 0, 1);
    return vec2_sub(off, vec2_scale(shock->runs, share));
}

/* the wind that it adds there, over the ground and away from its middle */
static inline Vec2 shock_wind(const Shock *shock, Vec2 at) {
    const Vec2 off = shock_off(shock, at);
    const float runs_m = SHOCK_MPS * shock->age_s + 0.15f, far_sq = vec2_dot(off, off);
    /* PERF: most of the grass lies before the ring or behind it; e^-9 is a breath of 1 mm/s */
    const float before_m = runs_m + SHOCK_FELT * SHOCK_FRONT_M + SHOCK_SPARE_M;
    const float behind = fmaxf(runs_m - SHOCK_FELT * SHOCK_TAIL_M - SHOCK_SPARE_M, 0);
    if (far_sq > before_m * before_m || far_sq < behind * behind) {
        return (Vec2){ 0, 0 };
    }
    const float far_m = vec2_len(off), behind_m = runs_m - far_m;
    const float wide_m = behind_m < 0 ? SHOCK_FRONT_M : SHOCK_TAIL_M;
    const float front = (behind_m / wide_m) * (behind_m / wide_m);
    if (front > SHOCK_FELT * SHOCK_FELT) {
        return (Vec2){ 0, 0 };
    }
    const float share = expf(-front);
    const float drags = SHOCK_DRAGS * expf(-far_m / SHOCK_NEAR_M);
    const Vec2 way =
        vec2_add(vec2_scale(off, 1 / fmaxf(far_m, 0.05f)), vec2_scale(shock->along, drags));
    return vec2_scale(way, SHOCK_WIND_MPS * share * shock_left(shock) / fmaxf(vec2_len(way), 0.1f));
}
#endif
