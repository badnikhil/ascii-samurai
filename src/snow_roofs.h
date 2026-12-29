/* snow_roofs: the snow on the slopes of the houses. Each long slope is told in lots, side by side.
 * The weight of what lies on one pulls it down the straw; when that is more than the lot can hold,
 * it cracks loose, slides off whole and comes down before the eaves in lumps (snow_air.h). New
 * snow makes it heavier, a hearth below and mild air make it slippery, and a tree that crashes down
 * near by shakes it loose. */
#ifndef SNOW_ROOFS_H
#define SNOW_ROOFS_H
#include "snow_air.h"
#include "village.h"

#define ROOF_SIDES 2 /* 0: over the front, 1: over the back */
#define ROOF_LOTS 4  /* of a side, at most */
#define ROOF_SLABS 6 /* kept for the picture: a power of two is not needed */

typedef struct { /* where a lot is; level measures */
    Vec2 eave_m;    /* the middle of its lower edge, in the world */
    Vec2 along, up; /* unit: along the eaves; from them towards the ridge */
    float half_m, deep_m; /* half its breadth; from the eaves to the ridge */
    float rise;     /* metres up for each metre in */
    float eave_z_m; /* the top of the straw at the eaves, in the world */
} RoofLotPlace;

typedef struct { /* one that slides or has slid */
    RoofLotPlace place;
    float waits_s;     /* it has cracked and still hangs so long */
    float down_m, mps; /* along the slope */
    float thick_m;
    int32_t rows_off;  /* so many rows of lumps have gone over the edge */
    float bare;        /* 1, and less as new snow falls */
    int32_t house, side, lot; /* house: -1 for a roof that is none */
} RoofSlab;

typedef struct {
    uint32_t begins, steps, slid; /* the last slab is slabs[(slid - 1) % ROOF_SLABS] */
    RoofSlab slabs[ROOF_SLABS];
    float weight_left[VILLAGE_BUILDINGS_MAX][ROOF_SIDES][ROOF_LOTS]; /* 0: all has slid off .. 1 */
    uint32_t heard_knock; /* Wood.knocked by then */
} SnowRoofs;

typedef struct {
    const Village *village;
    const struct Wood *wood; /* what crashes down */
    const struct RoofFires *fires;
    const Terrain *terrain;
    Snow *snow;
    SnowAir *air;
    float air_c, hours; /* hours: of the calendar, in this step */
} SnowRoofsAround;
void snow_roofs_step(SnowRoofs *roofs, const SnowRoofsAround *around);
/* All that lies on a slope which is no house's lets go now. Side: as RoofLotPlace.up is to the left
 * (0) or to the right (1) of `along`. False: too many slide just now. */
bool snow_roofs_throw(SnowRoofs *roofs, Snow *snow, const RoofLotPlace *slope, int32_t side);

int32_t snow_roof_lots(const House *house); /* of each side */
RoofLotPlace snow_roof_lot(const House *house, int32_t side, int32_t lot);
/* from the eaves to the ridge along the straw: so far a slab has to go */
static inline float snow_slab_slope_m(const RoofSlab *slab) {
    return slab->place.deep_m * sqrtf(1 + slab->place.rise * slab->place.rise);
}
#endif
