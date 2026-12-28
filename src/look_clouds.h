/* look_clouds: the shadows of clouds on the land of the 3D picture. They drift with the wind of the
 * simulation and cover as much of the land as the weather has clouds. Picture only. */
#ifndef LOOK_CLOUDS_H
#define LOOK_CLOUDS_H
#include <stdint.h>

#include "vec.h"
#include "wind.h"

#define CLOUD_TEXELS 128
#define CLOUD_ROUND_M 512.0f /* the map covers so much; then it comes again without a seam */
#define CLOUD_SHADE 0.5f     /* so much of the light a cloud takes away */
/* half the breadth of an edge, in levels of the map; by eye: at twice as much the shadows pass for
 * patches of the grass */
#define CLOUD_SOFT 0.05f

/* In the sky a larger wave of the same map gathers them far off, so that nobody sees it repeat. */
#define CLOUD_SKY_ROUND_M 4096.0f
/* Where they hang in the picture, over her. Lower than real ones, as they are smaller: a cloud 50 m
 * wide here looks as one of 200 m does at 1000 m. */
#define CLOUD_BASE_M 250.0f
/* the sine of 20 degrees: a lower light would drive the shadows over the land at the pace of our
 * short days, faster than any wind */
#define CLOUD_LOWEST_THROW 0.35f

typedef struct {
    Vec2 corner_m; /* where on the map the world's corner lies, 0 .. CLOUD_ROUND_M */
    Vec2 sky_m;    /* the same for the clouds themselves, 0 .. CLOUD_SKY_ROUND_M */
    Vec2 mps;      /* how fast they go */
    float share;   /* 0..1 of the land in shade */
    float parted_m; /* so far round her they have parted; 0: they have not (sim_rain_call.h) */
} LookClouds;

/* back_s: so long before the wind field's own moment */
LookClouds look_clouds_at(const WindField *wind, float cloud_cover, uint32_t seed, float back_s);

/* the same clouds with their shadows where this light throws them: under a cloud that hides it */
LookClouds look_clouds_thrown(LookClouds clouds, Vec3 to_light);

/* CLOUD_TEXELS squared; the caller frees it; NULL without memory. A cloud lies where the map is
 * under a level: a share s of its texels is under 255 s. */
uint8_t *look_clouds_map(void);
#endif
