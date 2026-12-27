/* rain_fixture: what the tests of rain share: test_rain.c, test_rain_cover.c. */
#ifndef RAIN_FIXTURE_H
#define RAIN_FIXTURE_H
#include <math.h>

#include "clock.h"
#include "rain.h"

#define SEED 7u
#define POSTS 128
#define SETTLE_STEPS 120
#define WARM_C 20.0f

typedef struct {
    Rain rain, other;
    Atmosphere air;
    WindField wind;
    Terrain terrain;
    Colliders colliders;
    RainAround around;
} Yard;

static inline bool yard_setup(Yard *fixture);
static inline void yard_teardown(Yard *fixture);
static inline void step_n(Yard *yard, Rain *rain, int32_t steps);
static inline void set_wind(Yard *yard, float east_mps);
static inline RainCover flat_roof(void);

static inline bool yard_setup(Yard *fixture) {
    rain_init(&fixture->rain, SEED);
    rain_init(&fixture->other, SEED);
    fixture->air.temp_c = WARM_C;
    fixture->around = (RainAround){ .air = &fixture->air,
                                    .wind = &fixture->wind,
                                    .terrain = &fixture->terrain,
                                    .colliders = &fixture->colliders,
                                    .centre_m = { 64, 64 } };
    return terrain_init(&fixture->terrain, POSTS, POSTS) && colliders_init(&fixture->colliders, 16);
}

static inline void yard_teardown(Yard *fixture) {
    colliders_shutdown(&fixture->colliders);
    terrain_shutdown(&fixture->terrain);
}

static inline void step_n(Yard *yard, Rain *rain, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        yard->around.step++;
        rain_step(rain, &yard->around, SIM_DT_S);
    }
}

/* the same everywhere, without gusts */
static inline void set_wind(Yard *yard, float east_mps) {
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        yard->wind.spline_u[i] = east_mps;
    }
}

/* 4 m by 4 m, 3 m high */
static inline RainCover flat_roof(void) {
    return (RainCover){ { 66, 65 }, { 2, 2 }, 3.2f, 0.2f, { 0, 0 }, false, RAIN_ON_ROOF, 0 };
}
#endif
