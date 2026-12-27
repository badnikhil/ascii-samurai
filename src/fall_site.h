/* fall_site: where on the island a stream could fall over a face of rock. Only for waterfall.c,
 * which then cuts the fall there. */
#ifndef FALL_SITE_H
#define FALL_SITE_H
#include <stdint.h>

#include "biomes.h"
#include "terrain.h"
#include "vec.h"

/* what the gorge of a fall takes up */
#define FALL_GORGE_MOST_M 95.0f /* below the lip */
#define FALL_WAY_OVER_M 14.0f   /* the way of the water is taken over so many metres */
#define FALL_ABOVE_M 34.0f      /* so far above the lip the bed is laid: there it is a spring */
#define FALL_BASIN_WIDE_M 7.0f
#define FALL_STREAM_FALLS 0.010f
#define FALL_STREAM_DEEP_M 0.24f

#define FALL_TRIES 12 /* places that are looked at closely, the best first */

typedef struct {
    int32_t post; /* of the lip */
    Vec2 way;
    float high_m, score;
} FallSite;

typedef struct { /* looked at closely, and not fit */
    Vec2 lip[FALL_TRIES];
    int32_t count;
} FallRefused;

/* the best place that is not refused; its score is 0 when there is none */
FallSite fall_site_best(const Terrain *t, const Biomes *biomes, const FallRefused *refused);
/* The neighbour through which most water runs; the post itself at a mouth. Catchments are kept in
 * steps, so two posts of one stream may have the same: then the lower one is next. */
int32_t fall_site_downstream(const Terrain *t, int32_t post);
/* the neighbour from which most of the water comes; the post itself at a spring */
int32_t fall_site_upstream(const Terrain *t, int32_t post);
Vec2 fall_site_place(const Terrain *t, int32_t post); /* of a post, metres */
#endif
