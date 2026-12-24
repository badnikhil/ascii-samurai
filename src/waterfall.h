/* waterfall: the one place of an island where a stream falls over a face of rock into a pool.
 * No stream of the island drops by more than a metre at once, so the fall is cut back into a steep
 * valley from below, as nature does it: a hard layer holds the lip, under it the water has carried
 * the ground away. Only lowers the land, like water_beds; beyond the gorge nothing changes. A seed
 * whose streams have no fit place has no waterfall. */
#ifndef WATERFALL_H
#define WATERFALL_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "terrain.h"

#define FALL_LINE_MAX 160
#define FALL_LIP_HALF_M 2.6f     /* half the width over which the water is spread at the lip */
#define FALL_POOL_LONG_M 3.6f    /* half the size of the pool, down the stream and across */
#define FALL_POOL_WIDE_M 4.7f
#define FALL_POOL_AT_M 3.6f      /* its middle, from the lip */
#define FALL_POOL_DEEP_M 0.95f   /* chest deep: she can stand everywhere */
#define FALL_WALLS_M 15.0f       /* so far down the stream rock stands on both sides */
#define FALL_SILL_M 0.12f         /* the stream is so much lower behind the sill of the pool */
#define FALL_LEDGE_M 0.12f       /* of the floor behind the water, over the pool */
#define FALL_CAVE_M 1.9f         /* so far the rock is hollowed out behind the lip */
#define FALL_CAVE_HIGH_M 3.4f    /* and so high */
#define FALL_CAVE_HALF_M 3.3f

typedef struct { /* a point in the middle of the stream */
    Vec2 at;
    float level_m, half_m; /* the surface there, and half its width */
    float along_m;         /* from the lip, below 0 above it */
} FallLinePoint;

typedef struct {
    bool is_there;
    Vec3 lip;     /* the middle of the edge, on the rock */
    Vec2 way;     /* unit: where the water goes there */
    float high_m; /* from the pool's surface to the lip */
    float level_m; /* of the pool */
    float flow_m3s; /* in dry weather */
    float fullness; /* how many times that it is now: see waterfall_follow_rain */
    FallLinePoint line[FALL_LINE_MAX]; /* from above the lip down to where the old bed goes on */
    int32_t line_count;
    uint32_t hash; /* of the fall and of all the land that it changed */
} Waterfall;

/* Looks for the best place on land that biomes_make has mapped, cuts the fall into it and notes
 * its water on the map. No fit place: is_there is false and nothing has changed. */
void waterfall_make(Waterfall *fall, Terrain *t, Biomes *biomes);

/* More water after rain: rain_mm is what came down in the last FALL_REMEMBERS_DAYS. */
#define FALL_REMEMBERS_DAYS 0.75
void waterfall_follow_rain(Waterfall *fall, float rain_mm);

/* a point as the fall sees it: x down the stream from the lip, y to the left of that */
static inline Vec2 waterfall_local(const Waterfall *fall, Vec2 at_m) {
    const Vec2 off = { at_m.x - fall->lip.x, at_m.y - fall->lip.y };
    return (Vec2){ vec2_dot(off, fall->way), off.y * fall->way.x - off.x * fall->way.y };
}
static inline Vec2 waterfall_world(const Waterfall *fall, Vec2 local) {
    return (Vec2){ fall->lip.x + local.x * fall->way.x - local.y * fall->way.y,
                   fall->lip.y + local.x * fall->way.y + local.y * fall->way.x };
}
/* Where the face stands, by a point of waterfall_local: metres in front of it, below 0: in the
 * rock. Exact enough within a few metres of it. */
float waterfall_before_face_m(Vec2 local);
/* 1 in the middle of the pool, 0 on its shore, below 0 outside */
float waterfall_in_pool(Vec2 local);
Vec2 waterfall_shore(const Waterfall *fall); /* dry ground by the pool, where one comes to it */
/* 1 where one stands before the fall and wants to see all of it, 0 a few metres farther off: there
 * the camera looks up at it. */
float waterfall_draws_the_eye(const Waterfall *fall, Vec2 at_m);
/* The surface of its water at a point; false: none within reach. It goes on into the banks, where
 * the ground cuts it, as biomes_water_level_m does. */
bool waterfall_level_at(const Waterfall *fall, Vec2 at_m, float *out_level_m);
/* unit: where the stream goes beside a point */
Vec2 waterfall_way_at(const Waterfall *fall, Vec2 at_m);
#endif
