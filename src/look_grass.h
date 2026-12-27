/* look_grass: the grass of a picture: a tuft for each awake cell round her and for each metre of
 * the far land, and the squares of ground that are in sight. */
#ifndef LOOK_GRASS_H
#define LOOK_GRASS_H
#include <stdint.h>

#include "grass.h"

struct LookScene;

#define LOOK_NEAR_CELLS (GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS)
#define LOOK_CELLS_PER_M 4 /* 1 / GROUND_CELL_M */
#define LOOK_TILE_M 2
#define LOOK_TILES_MAX 4000 /* all within GRASS_REACH_M: some 3 850 */

typedef struct { /* one cell of the grass, as the shader reads it */
    /* way: grass_way_code of the lying ones; where none lie, how much is cut off, 255: all */
    uint8_t cover, length_cm, way, lying;
} LookTuft;

#define LOOK_LEAN_MAX_RAD 2.0f /* of the numbers below */
typedef struct {               /* how far a tuft leans, 32767 = LOOK_LEAN_MAX_RAD */
    int16_t x, y;
} LookLean;

typedef struct {
    int32_t cols, rows; /* one tuft for each metre of the land, for the far grass */
    LookTuft *map;      /* owned */
    uint32_t map_hash;  /* Grass.fields_hash that it was made from */
    GroundRect awake;
    LookTuft *near;           /* owned: the awake cells, GROUND_ACTIVE_COLS to a row */
    LookLean *lean;           /* owned, the same cells */
    uint8_t lying_share[256]; /* of LookTuft.lying, by Grass.lying */
} LookGrass;

/* When time is short grass beyond GRASS_FAR_M loses up to GRASS_FAR_SAVES of its blades, the last
 * ones of each square first; GRASS_FADES of them are just going. grass.glsl has these too. */
#define GRASS_FAR_M 20.0
#define GRASS_FAR_SAVES 0.72
#define GRASS_FADES 0.15

typedef struct { /* a square of ground with blades on it, in sight */
    float x, y;  /* its south-west corner, whole metres in the world */
} LookTile;

void look_grass_collect(LookGrass *out, const Grass *grass, float alpha);
/* PERF: the squares round the camera out to GRASS_REACH_M, 3 850 of them. Its right-hand axis is
 * level, so most are out of the picture before their height is asked for. */
void look_tiles_collect(struct LookScene *look);
/* how much of a cell is mown, 255: all of it */
uint8_t look_grass_share_cut(const Grass *grass, int32_t cell);
#endif
