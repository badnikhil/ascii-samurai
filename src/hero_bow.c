#include "hero_bow.h"

#include "vec.h"

/* One breath down, one below, one up, as etiquette teaches the bow; the times are taste. */
#define DOWN_S 0.8f
#define BELOW_S 0.7f

void hero_bow_begin(HeroBow *bow) {
    bow->hold_s = (1 - bow->depth) * DOWN_S + BELOW_S;
}

void hero_bow_step(HeroBow *bow, bool may, float dt_s) {
    bow->hold_s = may ? fmaxf(bow->hold_s - dt_s, 0) : 0;
    bow->depth = clampf(bow->depth + (bow->hold_s > 0 ? dt_s : -dt_s) / DOWN_S, 0, 1);
}

float hero_bow_rad(const HeroBow *bow, float deepest_rad) {
    return deepest_rad * bow->depth * bow->depth * (3 - 2 * bow->depth);
}
