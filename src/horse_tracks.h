/* horse_tracks: where its hooves came down, on what and how hard: for the marks they leave, the dust
 * and drops they throw up, and their sound. */
#ifndef HORSE_TRACKS_H
#define HORSE_TRACKS_H
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

#define HORSE_TRACKS_MAX 192 /* a minute of a walk, a hundred metres of a gallop */

typedef struct {
    Vec3 at;
    float heading_rad;
    float hard;     /* 0..1: a walk .. a gallop */
    float grass_m;  /* how much stands there */
    uint32_t step;  /* of the simulation */
    uint8_t ground; /* a FootingKind */
    bool is_dry;    /* the soil: it throws up dust */
} HorseTrack;

typedef struct {
    HorseTrack all[HORSE_TRACKS_MAX];
    int32_t count; /* so many so far: the nth is all[n % HORSE_TRACKS_MAX] */
} HorseTracks;
#endif
