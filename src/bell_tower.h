/* bell_tower: the open tower of the temple bell: where it stands at the edge of a village, what of
 * it is solid and what keeps off rain and snow, and its shape. What moves in it is temple_bell.h. */
#ifndef BELL_TOWER_H
#define BELL_TOWER_H
#include "grass.h"
#include "rain.h"
#include "snow_roofs.h"
#include "temple_bell.h"
#include "trees.h"
#include "village.h"

/* over the ground under its middle */
#define TOWER_FLOOR_M 0.50f
/* over the floor; the roof slopes to both sides of the beam */
#define TOWER_EAVE_UP_M 2.77f
#define TOWER_RISE 0.62f
#define TOWER_DEEP_M 2.60f /* from under the ridge to the eaves */
#define TOWER_HALF_LONG_M 2.75f
#define TOWER_RIDGE_UP_M (TOWER_EAVE_UP_M + TOWER_DEEP_M * TOWER_RISE)
#define TOWER_RIDGE_BEAM_M 0.115f /* lies on it, so high */
/* the hooks of its two paper lanterns: at x and y, and at -x and -y */
#define TOWER_LAMP_M { 1.55f, 1.95f, 2.98f }
#define TOWER_LAMP_CORD_M 0.34f

typedef struct { /* borrowed */
    Village *village;
    MappedLand land;
    const Trees *trees;
    Colliders *colliders;
    Rain *rain;
    Grass *grass;
} TowerSite;
/* On the highest open ground near the edge of the village, rather where water lies beside it. After
 * all else that is solid is there, before the ways of the people. Without room there is no bell. */
void bell_tower_stand(TempleBell *bell, const TowerSite *site);
/* where somebody stands to take the rope, so far as it hangs now */
Vec2 bell_stand_m(const TempleBell *bell, float beam_rad);
/* side 0: the slope over y below 0 */
RoofLotPlace bell_roof_lot(const TempleBell *bell, int32_t side);
#endif
