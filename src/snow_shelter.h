/* snow_shelter: where roofs and crowns keep the snow off the ground and where walls keep the sun
 * off the snow. Only for snow.c. */
#ifndef SNOW_SHELTER_H
#define SNOW_SHELTER_H
#include "snow.h"

/* made anew when a village or a cover has come: 20 ms, once in a game */
void snow_shelter_follow(Snow *snow, const SnowAround *around);
/* x open, y sun, each 0..1; z SnowMoved.ground */
Vec3 snow_shelter_at(const Snow *snow, Vec2 at_m);
#endif
