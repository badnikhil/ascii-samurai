/* snow_moved: snow that is no longer where it fell: heaps under the eaves, ground and roofs that a
 * fire has melted bare. It is kept on the map of the houses (Snow.shelter, half a metre a cell);
 * beside that map snow lies as it fell. */
#ifndef SNOW_MOVED_H
#define SNOW_MOVED_H
#include "snow.h"

void snow_moved_forget(Snow *snow);
/* so much comes down there, spread as wide as that; what was melted is filled first */
void snow_moved_pile(Snow *snow, Vec2 at_m, float m3, float wide_m);
/* 0..1 of a roof is bare over that place; 1 stays 1 until new snow falls (snow_moved_step) */
void snow_moved_bare_roof(Snow *snow, Vec2 at_m, float bare);
/* new snow closes what is bare again; hours: of the calendar */
void snow_moved_step(Snow *snow, float hours);

typedef struct { /* what warms the snow round it */
    Vec2 at_m;
    float up_m; /* the middle of the flames over the ground */
    float watts; /* that it radiates */
} SnowWarmth;
/* An open flame melts the ground in a ring: farther out the frost takes more than comes. */
void snow_moved_melt(Snow *snow, const SnowWarmth *flame, float air_c, float hours);
/* the warm air of a hearth under a roof; the patch grows as long as it burns */
void snow_moved_melt_roof(Snow *snow, Vec2 hearth_m, float air_c, float hours);

/* the middle of a cell, and the cell of a place: -1 beside the map */
Vec2 snow_moved_middle(const Snow *snow, int32_t cell);
int32_t snow_moved_cell(const Snow *snow, Vec2 at_m);
#endif
