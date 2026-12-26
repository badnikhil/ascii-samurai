/* water_beds: beds that can hold water, pressed into the heights of the island once at start-up.
 * The land that terrain_generate makes drains everywhere and its streams run level with their
 * banks, so water would spill at once. Nothing is ever raised, and only the pond, the rivers and a
 * few metres of bank change. Whoever calls these calls terrain_update_height_bounds afterwards. */
#ifndef WATER_BEDS_H
#define WATER_BEDS_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "terrain.h"

#define POND_RADIUS_M 16.0f
#define POND_FREEBOARD_M 0.05f /* the full pond stays so far below the land around it */

typedef struct {
    Vec2 at_m;
    uint32_t seed; /* of its shore */
} PondSite;

/* How far inside its shore a point is; below 0: outside. Metres, but where the shore winds. */
float pond_inside_m(const PondSite *site, Vec2 at_m);
/* digs a bowl with gentle shores and returns the height of the full pond */
float water_beds_dig_pond(Terrain *t, const PondSite *site);

/* half the width of the water in a river at its usual depth; root_m: see RIVER_ROOT_M */
float river_half_width_m(float root_m);
float river_depth_m(float root_m); /* and that depth, but for its pool: river_pool.h */
/* Lowers the beds of all rivers so far that this water stays between the banks down to the sea,
 * and always downhill. The last metres before the shore get below the level of the sea, which
 * comes in there. False (with a message) when the memory is not there; the land is then as it was.
 */
MUST_CHECK bool water_beds_cut_rivers(Terrain *t);
/* the surface of the river next to a point, on land with cut beds; the level of the sea if there is
 * no river within a few metres */
float river_level_m(const Terrain *t, Vec2 at_m);
#endif
