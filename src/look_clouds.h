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
/* half the breadth of an edge, as a share of the map: some 8 m from light to shade, as the sun,
 * half a degree wide, makes it under a cloud 1000 m high */
#define CLOUD_SOFT 0.05f

typedef struct {
    Vec2 corner_m; /* where on the map the world's corner lies, 0 .. CLOUD_ROUND_M */
    float share;   /* 0..1 of the land in shade */
} LookClouds;

/* back_s: so long before the wind field's own moment */
LookClouds look_clouds_at(const WindField *wind, float cloud_cover, uint32_t seed, float back_s);

/* CLOUD_TEXELS squared; the caller frees it; NULL without memory. A cloud lies where the map is
 * under a level: a share s of its texels is under 255 s. */
uint8_t *look_clouds_map(void);
#endif
