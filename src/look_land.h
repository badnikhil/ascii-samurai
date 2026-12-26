/* look_land: the ground and the fresh water of the island as the 3D picture reads them: what each
 * metre is made of, by the same rule as in the flat views, and how high water stands over it and
 * which way it runs. Worked out once for a land. Nothing of it goes back into the sim, where the
 * beds are dry. */
#ifndef LOOK_LAND_H
#define LOOK_LAND_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"

#define LOOK_DEEP_M 8.0f   /* 32767 of LookWater.depth */
#define LOOK_FAST_MPS 2.0f /* and of its flow */
#define LOOK_MIRROR_M 7.0f /* water farther from her than this does not show her */

typedef struct {            /* one post, as the shader reads it: four parts of 32767 */
    int16_t depth;          /* of the water at rest; below 0: the ground is higher */
    int16_t flow_x, flow_y; /* east and north */
    int16_t way; /* above 0: a brook, which has no bed: water between pebbles; below 0: how much of
                    the ground round it is trodden, so that a path has a middle and an edge */
} LookWater;

typedef struct {
    int32_t cols, rows;  /* posts, as those of the terrain */
    uint8_t *ground;     /* owned: a GroundMaterial each */
    LookWater *water;    /* owned */
    const float *height; /* these three: the land that it was made from; `height` is borrowed */
    uint32_t posts_hash, biomes_hash;
    float pond_level_m;
    uint32_t made; /* how many lands so far: a new number when the card has to load it again */
} LookLand;

/* does nothing when it knows this land; without memory (with a message) the ground is plain earth
 */
void look_land_collect(LookLand *out, MappedLand land);
void look_land_free(LookLand *land); /* safe on a zeroed one */

/* The level of the fresh water round a point, without a jump as the point moves. False: none is
 * near. */
bool look_land_level_near(const LookLand *land, Vec3 at_m, float *out_level_m);
/* whether there is water within reach_m of a place */
bool look_land_has_water_within(const LookLand *land, Vec2 at_m, float reach_m);
/* How far water of this level lifts whoever stands in it at foot_m, metres: they wade up to the
 * chest, and where it is deeper it carries them. For the picture alone. */
float look_carried_m(float foot_m, float level_m);
#endif
