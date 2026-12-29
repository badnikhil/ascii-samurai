/* grass_fire: fire that runs through the grass. A net of cells of half a metre lies over the awake
 * ground (ground.h). A burning cell warms those round it, most of all downwind and uphill; one that
 * has been warmed enough catches, burns for some seconds and leaves black ground. Where no grass
 * grows (paths, water, sand, stone) and where it is wet nothing catches. Rain puts it all out.
 *
 * How fast it gets from cell to cell is the speed of a front of fire that way (front_mps), so the
 * whole front goes at that speed too. What burnt stays black for good; the grass itself grows again
 * by the calendar, as after a cut. Flames, smoke and light are the picture's (look_grass_fire.h). */
#ifndef GRASS_FIRE_H
#define GRASS_FIRE_H
#include <stdbool.h>
#include <stdint.h>

#include "fire.h"
#include "grass.h"
#include "must_check.h"
#include "puddles.h"
#include "terrain.h"
#include "wind.h"

#define GRASS_FIRE_CELL_M 0.5f
#define GRASS_FIRE_TALLEST_M 1.0f /* of a cell's fuel_m */

enum {
    GRASS_FIRE_GROUND_CELLS = 2, /* cells of the ground along a side of one of these */
    GRASS_FIRE_COLS = GROUND_ACTIVE_COLS / GRASS_FIRE_GROUND_CELLS,
    GRASS_FIRE_ROWS = GROUND_ACTIVE_ROWS / GRASS_FIRE_GROUND_CELLS,
    GRASS_FIRE_CELLS = GRASS_FIRE_COLS * GRASS_FIRE_ROWS
};

typedef struct {
    float heat;    /* 0 .. 1: then it catches */
    float burns_s; /* since it caught; 0: it does not burn */
    float fuel_m;  /* how high its grass stood then, times the share of the ground it covered */
    float grown;   /* 0 .. 1: the flames of its grass, against the tallest of such grass */
    float flames;  /* 0 .. 1: how much it burns, with the oil on it */
    float oil;     /* 1 .. 0: what was splashed on it burns off, at once and high */
    float glows;   /* 0 .. 1: embers on the ground, for some seconds after the flames too */
} GrassFireCell;

typedef struct {
    /* world cell (ix, iy), counted in half metres, is at [iy % ROWS][ix % COLS] */
    GrassFireCell cells[GRASS_FIRE_CELLS];
    float warmed_per_s[GRASS_FIRE_CELLS]; /* in this tick; at 1 a cold cell catches in a second */
    GroundRect rect;                      /* the cells that are awake, in half metres */
    uint8_t *burnt;                       /* owned, for the whole ground: 0 .. 255 black */
    int32_t burnt_cols, burnt_rows;
    GroundRect scar; /* all that ever burnt lies in it, in half metres; no cells: nothing did */
    uint32_t steps;
    int32_t caught;  /* cells, since the start */
    int32_t burning; /* now */
    bool is_alive;   /* something burns, glows or is warm, or things burn */
    float soaked;    /* 0 .. 1: how much of its heat goes into rain */
    float hisses;    /* 0 .. 1: rain that turns to steam on it now */
    float flames;    /* of all cells together, */
    Vec2 middle_m;   /* and where the middle of them is */
} GrassFire;

typedef struct {
    float strong;
    Vec2 way; /* unit: the heat goes that way */
} GrassFireHeat;

typedef struct { /* borrowed */
    const Terrain *terrain;
    const WindField *wind;
    const Puddles *puddles;
    const Fires *fires; /* those on the ground may light the grass beside them */
    Grass *grass;
    float rain_mm_h;
    bool has_snow;
    bool things_burn; /* wood, banners, houses: the rain has them to put out too, by GrassFire.soaked */
} GrassFireAround;

MUST_CHECK bool grass_fire_init(GrassFire *fire, const GroundGrid *grid);
void grass_fire_shutdown(GrassFire *fire); /* safe on a zeroed one */
/* sets the grass there on fire, with oil or without; false: nothing there can burn */
bool grass_fire_light(GrassFire *fire, const GrassFireAround *around, Vec2 at_m, bool with_oil);
void grass_fire_step(GrassFire *fire, const GrassFireAround *around);
uint32_t grass_fire_hash(uint32_t hash, const GrassFire *fire); /* `hash` if nothing ever burnt */

/* NULL: asleep. Cells count half metres, here and below. */
const GrassFireCell *grass_fire_at(const GrassFire *fire, GroundCell cell);
/* the way from the nearest flames to that place, 0: there are none within reach_m */
Vec2 grass_fire_way_off(const GrassFire *fire, Vec2 at_m, float reach_m);
/* how long its flames are now, from the ground to their tips, in that wind */
float grass_fire_flame_m(const GrassFireCell *cell, Vec2 wind_mps);
/* What somebody who stands there feels of the flames that are near: at 1 it is too much for her. */
GrassFireHeat grass_fire_heat_at(const GrassFire *fire, Vec2 at_m, Vec2 wind_mps);
/* the part of that which a flame gives that is so large as seen and so far away */
float grass_fire_felt(float seen_m2, float far_m);
/* how fast a front goes along `way`, a unit vector; slope: rise over run that way */
float grass_fire_front_mps(Vec2 wind_mps, Vec2 way, float slope);
/* embers and ash come down there from something else that burns: the ground is black for good */
void grass_fire_scorch(GrassFire *fire, Vec2 at_m);
/* do flames stand on the way? */
bool grass_fire_bars(const GrassFire *fire, Vec2 from_m, Vec2 to_m);

static inline Vec2 grass_fire_centre(GroundCell cell) {
    return (Vec2){ ((float)cell.ix + 0.5f) * GRASS_FIRE_CELL_M,
                   ((float)cell.iy + 0.5f) * GRASS_FIRE_CELL_M };
}
static inline GroundCell grass_fire_cell_of(Vec2 at_m) {
    return (GroundCell){ floor_to_i32(at_m.x / GRASS_FIRE_CELL_M),
                         floor_to_i32(at_m.y / GRASS_FIRE_CELL_M) };
}
/* of an awake cell: they all lie on the map, so no number is below 0 */
static inline int32_t grass_fire_index(GroundCell cell) {
    return cell.iy % GRASS_FIRE_ROWS * GRASS_FIRE_COLS + cell.ix % GRASS_FIRE_COLS;
}
#endif
