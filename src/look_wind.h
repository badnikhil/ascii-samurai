/* look_wind: the wind round her as the picture shows it: its field, its gusts as lines across it
 * and the wave that runs through the grass. */
#ifndef LOOK_WIND_H
#define LOOK_WIND_H
#include "vec.h"
#include "wind.h"

struct LookScene;

/* The gusts as one sees them run through a meadow: lines across the wind. The wind is averaged
 * along such lines, which leaves its fronts and largest gusts and takes the small eddies away. */
#define LOOK_GUST_BINS 128
#define LOOK_GUST_BIN_M 1.5f
typedef struct {
    Vec2 heading;                    /* unit: the way the wind blows, 0 in a calm */
    float first_m;                   /* bin 0 along the heading, from the world's corner */
    float over_mean[LOOK_GUST_BINS]; /* the wind there against its mean: 0.1 is a tenth more */
} LookGusts;

/* A wave that runs through the grass with the drifting air of the simulation. The gusts there are
 * 20 to 60 m long and the picture shows 14, so of them alone one never sees where one begins. */
#define LOOK_FRONT_M 21.0f /* a front in every so many metres of air (wave_at in meadow.glsl) */
#define LOOK_AIR_M (256 * LOOK_FRONT_M) /* after so many the first one comes again */
typedef struct {
    float at_her_m; /* how far along in the air she stands, 0 .. LOOK_AIR_M */
    float lean_rad;
    double drift_x_m, drift_y_m; /* and the air, when that was worked out */
    Vec2 her_m;
} LookWave;

void look_wind_collect(struct LookScene *look, const WindField *wind);
/* how far it has blown, modulo 8 LOOK_SEED_BOX_M, back_s before the end of the step */
Vec2 look_wind_air_at(const WindField *wind, float back_s);
#endif
