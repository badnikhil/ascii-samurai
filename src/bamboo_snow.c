#include "bamboo_snow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "hash.h"

#define FULL_MM 14.0f   /* so much snowfall, as water, fills a crown; an estimate */
#define THAWS_MM_H 0.8f /* when none is left on the ground */
/* A full load takes so much of the stiffness of an upright culm: a weight m at the height h tips
 * it further by m g h for each radian. */
#define WEIGHS 0.62f
#define HOLDS_LEAST 0.50f /* of a full load; each culm its own, and another one each time */
#define SHAKEN_MPS 1.40f  /* the crown moves this fast: what lies on it comes loose */
#define HANGS_STILL_STEPS 300u /* the culms find their places first, once snow is just there */
#define SHAKEN_FROM 0.25f
#define LEFT 0.06f
#define BOWS_LESS 0.7f /* bent, it is stiffer (bamboo_sway.c) */
#define CROWN_AT 0.82f /* of the height */

static float holds(const BambooSnow *on, const Bamboo *bamboo, int32_t i);
static void begin(BambooSnow *on, Bamboo *bamboo, const Snow *snow);
static void weigh(BambooSnow *on, Bamboo *bamboo, int32_t i, float dt_s);
static void let_go(BambooSnow *on, const Bamboo *bamboo, int32_t i);

bool bamboo_snow_init(BambooSnow *on, const Bamboo *bamboo) {
    memset(on, 0, sizeof *on);
    on->load = calloc((size_t)bamboo->count + 1, sizeof *on->load);
    if (!on->load) {
        fprintf(stderr, "bamboo: out of memory\n");
    }
    return on->load != NULL;
}

void bamboo_snow_shutdown(BambooSnow *on) {
    free(on->load);
    memset(on, 0, sizeof *on);
}

void bamboo_snow_step(BambooSnow *on, Bamboo *bamboo, const Snow *snow, float hours, float dt_s) {
    on->step++;
    if (!snow_lies(snow) && !on->has_begun) {
        return;
    }
    if (!on->has_begun) {
        begin(on, bamboo, snow);
    }
    const float comes = snow->rate_mm_h * hours / FULL_MM;
    const float goes = snow_lies(snow) ? 0 : THAWS_MM_H * hours / FULL_MM;
    const BambooTiles *awake = &bamboo->awake;
    for (int32_t row = awake->y0; row <= awake->y1; row++) {
        const BambooRun run = bamboo_run(bamboo, row, awake->x0, awake->x1);
        for (int32_t i = run.from; i < run.to; i++) {
            if (!bamboo_is_shoot(&bamboo->culms[i])) {
                on->load[i] = clampf(on->load[i] + comes - goes, 0, 1);
                weigh(on, bamboo, i, dt_s);
            }
        }
    }
}

/* The snow that lies has fallen on the crowns too, and some have thrown it off already. */
static void begin(BambooSnow *on, Bamboo *bamboo, const Snow *snow) {
    const float fell = fminf(snow->lying_mm[0] / FULL_MM, 1);
    on->has_begun = true;
    on->began = on->step;
    for (int32_t i = 0; i < bamboo->count; i++) {
        const float own = unit_from_u32(hash_u32(bamboo->culms[i].seed ^ 0x5e0fu));
        on->load[i] =
            bamboo_is_shoot(&bamboo->culms[i]) ? 0 : fell * holds(on, bamboo, i) * own;
        const float bows = 1 / (1 - WEIGHS * on->load[i] * BOWS_LESS); /* it hangs there at once */
        bamboo->lean_x[i] *= bows;
        bamboo->lean_y[i] *= bows;
    }
}

static float holds(const BambooSnow *on, const Bamboo *bamboo, int32_t i) {
    const uint32_t own = hash2_u32(i, (int32_t)on->dumped, bamboo->culms[i].seed);
    return lerpf(HOLDS_LEAST, 1, unit_from_u32(own));
}

static void weigh(BambooSnow *on, Bamboo *bamboo, int32_t i, float dt_s) {
    const float tips = bamboo->spring[i] * WEIGHS * on->load[i] * dt_s;
    bamboo->rate_x[i] += tips * bamboo->lean_x[i];
    bamboo->rate_y[i] += tips * bamboo->lean_y[i];
    const float goes_mps = bamboo_aside_m(bamboo->culms[i].height_m,
                                          CROWN_AT * bamboo->culms[i].height_m) *
                           hypotf(bamboo->rate_x[i], bamboo->rate_y[i]);
    const bool is_shaken = goes_mps > SHAKEN_MPS && on->load[i] > SHAKEN_FROM &&
                           on->step - on->began > HANGS_STILL_STEPS;
    /* PERF: how much it holds is asked of a few in each step */
    const bool is_asked = ((uint32_t)i + on->step) % 32 == 0 && on->load[i] > HOLDS_LEAST;
    if (is_shaken || (is_asked && on->load[i] > holds(on, bamboo, i))) {
        let_go(on, bamboo, i);
    }
}

static void let_go(BambooSnow *on, const Bamboo *bamboo, int32_t i) {
    const BambooCulm *culm = &bamboo->culms[i];
    const float up_m = CROWN_AT * culm->height_m, aside = bamboo_aside_m(culm->height_m, up_m);
    on->dumps[on->dumped++ % BAMBOO_DUMPS] =
        (BambooDump){ { culm->x_m + aside * bamboo->lean_x[i],
                        culm->y_m + aside * bamboo->lean_y[i], culm->ground_m + up_m },
                      culm->ground_m,
                      on->load[i],
                      on->step };
    on->load[i] = LEFT;
}

uint32_t bamboo_snow_hash(const BambooSnow *on) {
    const uint32_t parts[] = { on->has_begun, on->dumped };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, parts, sizeof parts);
    for (uint32_t i = 0; i < BAMBOO_DUMPS && i < on->dumped; i++) {
        hash = fnv1a_bytes(hash, &on->dumps[i].share, sizeof on->dumps[i].share);
        hash = fnv1a_bytes(hash, &on->dumps[i].at, sizeof on->dumps[i].at);
    }
    return hash;
}
