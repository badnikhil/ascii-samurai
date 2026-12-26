/* bamboo_snow: the snow in the crowns of the bamboo. It weighs on them, and the farther a culm
 * leans the more, so they bow; when one holds no more, or something shakes it, all of it slides
 * off at once and the culm springs up. */
#ifndef BAMBOO_SNOW_H
#define BAMBOO_SNOW_H
#include <stdbool.h>
#include <stdint.h>

#include "bamboo.h"
#include "must_check.h"
#include "snow.h"

#define BAMBOO_DUMPS 16 /* a power of two */

typedef struct { /* what has slid off a crown */
    Vec3 at;     /* the middle of the crown */
    float ground_m, share; /* 0..1 of all that a crown can hold */
    uint32_t step;
} BambooDump;

typedef struct {
    float *load; /* owned; for each culm: 0 bare .. 1 all that a crown can hold */
    bool has_begun;
    uint32_t began, step, dumped; /* so many so far: the last is dumps[(dumped - 1) % BAMBOO_DUMPS] */
    BambooDump dumps[BAMBOO_DUMPS];
} BambooSnow;

MUST_CHECK bool bamboo_snow_init(BambooSnow *on, const Bamboo *bamboo);
void bamboo_snow_shutdown(BambooSnow *on);
/* after bamboo_step and snow_step. hours: of the calendar */
void bamboo_snow_step(BambooSnow *on, Bamboo *bamboo, const Snow *snow, float hours, float dt_s);
uint32_t bamboo_snow_hash(const BambooSnow *on);
#endif
