/* roof_fire: thatched roofs on fire, and the houses under them. A net of cells of half a metre lies
 * over each roof as seen from above. Fire goes from cell to cell by the rule of the grass
 * (grass_fire.h), and its slope helps it up. A cell chars, burns through and is a hole. The
 * rafters under it char too, and break when too little wood is left of them: then they and the
 * straw that they carried fall in. The walls below catch from the roof and burn from the top down;
 * posts, plaster and stone stay, black.
 *
 * roof_fire.c   the cells, the walls, what breaks
 * roof_frame.c  where the rafters are
 * sim_roof_fire.h: what sets a roof on fire, and what becomes of that which falls */
#ifndef ROOF_FIRE_H
#define ROOF_FIRE_H
#include "grass_fire.h"
#include "village.h"

#define ROOF_CELL_M 0.5f
#define ROOF_TIMBER_HALF_M 0.065f

enum {
    ROOF_COLS = 40, /* the largest house has 35, */
    ROOF_ROWS = 24, /* and 20 */
    ROOF_CELLS = ROOF_COLS * ROOF_ROWS,
    ROOF_TIMBERS_MAX = 64,
    ROOF_FALLS = 16
};

typedef struct {
    float heat;   /* 0 .. 1: then it catches */
    float burnt;  /* 0 .. 1 of its straw */
    float flames; /* 0 .. 1 */
    float wall;   /* 0 .. 1: how much of the wall under it is burnt; only where one stands */
    bool burns, wall_burns;
} RoofCell;

typedef struct { /* of the frame that carries the straw: a rafter, or a piece of the ridge */
    Vec3 low, high;   /* its ends: x and y along the axes of the house, z in the world */
    float burnt;      /* 0 .. 1 of its wood */
    float breaks_at;  /* so much of it; above 1 it holds out */
    int32_t leans_on; /* another one: it falls with that; -1: none */
    bool has_fallen;
} RoofTimber;

typedef struct {
    House house; /* a copy, made when it is first warmed */
    bool is_known, has_burnt;
    int32_t cols, rows;
    RoofCell cells[ROOF_CELLS]; /* [row * ROOF_COLS + col]; row 0 is over the front */
    RoofTimber timbers[ROOF_TIMBERS_MAX];
    int32_t timber_count;
    int32_t burning; /* cells of the roof and of the walls, now */
    float flames;    /* of all of them together, */
    Vec3 middle_m;   /* and where the middle of them is, in the world */
} RoofFire;

typedef struct {
    int32_t house, timber;
    bool with_straw; /* some was left on it */
    uint32_t step;
} RoofFall;

typedef struct RoofFires {
    RoofFire all[VILLAGE_BUILDINGS_MAX]; /* as Village.houses */
    uint32_t steps;
    int32_t burning; /* houses, now */
    uint32_t fell;   /* so many timbers so far: the last is falls[(fell - 1) % ROOF_FALLS] */
    RoofFall falls[ROOF_FALLS];
} RoofFires;

typedef struct { /* borrowed */
    const Village *village;
    const WindField *wind;
    GrassFire *grass; /* the ground under a roof goes black; its `soaked` puts out what burns */
    float wet;        /* 0 .. 1: thatch that stands in the open (wetness.h) */
} RoofFireAround;

void roof_fires_step(RoofFires *fires, const RoofFireAround *around);
/* a small flame is held to that place for dt_s; nothing happens where no thatch is */
void roof_fires_touch(RoofFires *fires, const RoofFireAround *around, Vec3 at, float dt_s);
/* something burns under that place at the eaves of a house: a spark flies up into the straw */
void roof_fires_spark(RoofFires *fires, const RoofFireAround *around, int32_t house, Vec2 at_m);
uint32_t roof_fires_hash(uint32_t hash, const RoofFires *fires); /* `hash` if none ever burnt */

/* the way from the nearest burning house to that place, 0: there is none within reach_m */
Vec2 roof_fires_way_off(const RoofFires *fires, Vec2 at_m, float reach_m);
/* as grass_fire_heat_at */
GrassFireHeat roof_fires_heat_at(const RoofFires *fires, Vec2 at_m);
/* is the straw over that place burnt through? */
bool roof_fires_is_open(const RoofFires *fires, Vec2 at_m);

/* the middle of a cell along the axes of its house */
Vec2 roof_cell_middle(const RoofFire *roof, int32_t cell);
/* from the axes of the house to the world, on the roof as it was built */
Vec3 roof_place(const House *house, Vec2 local_m);
/* how long the flames of a cell are now; is_wall: those of the wall under it */
float roof_flame_m(const RoofFire *roof, int32_t cell, bool is_wall);

/* for the files of this module */
void roof_frame_lay(RoofFire *roof);
#endif
