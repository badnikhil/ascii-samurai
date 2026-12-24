/* grass: what grows on the ground grid, and how it sways. Each 0.25 m cell holds one tuft: which
 * grass it is, how much of the cell it covers, how long its shoots are and how long they get. That
 * is stored for the whole ground, a byte each. The sway (lean and lean rate) is only alive around
 * the hero: it is kept for the active rect, in floats, and moves along with it. Grass outside
 * stands still at its rest lean, so of the sway a tile that wakes has nothing to catch up.
 *
 * A tuft is one damped cantilever whose state is the lean of its shoots, the angle between
 * vertical and the line from foot to tip, as a vector (east, north) in radians:
 *     lean'' = -w^2 (lean - target) - 2 z w lean',  w = grass_frequency_rad_s
 * with the damping z = GRASS_DAMPING + GRASS_DAMPING_PER_MPS * air, more in a wide swing. The
 * target is what the wind holds the tuft at; it is written anew before every grass_step
 * (grass_wind.h). After it, solid things move the tufts they meet out of their way
 * (grass_bodies.h). The single blades that are drawn come from grass_blade.h.
 *
 * Trodden grass is kept beside the sway: a share of a tuft's shoots is kinked and lies on the
 * ground whatever the others do, and rises again by the calendar. */
#ifndef GRASS_H
#define GRASS_H
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "ground.h"
#include "must_check.h"
#include "vec.h"

/* Frequency times length of an uncut shoot, m/s. Crops about as tall as Imperata sway at 0.6 to
 * 0.9 Hz (barley, wheat, plucked), 1.05 Hz (alfalfa, 0.69 m) and 2.5 Hz (wheat, 0.68 m); 0.8 gives
 * 1.2 Hz at 0.68 m. */
#define GRASS_SWAY_MPS 0.8f
/* short stubble is stiffer than this, but a 1/60 s step follows no faster sway */
#define GRASS_MAX_HZ 6.0f
#define GRASS_MIN_HZ 0.3f
/* of critical. A leaf that swings 30 degrees through still air loses about this much to drag */
#define GRASS_DAMPING 0.30f
/* A swing in moving air loses more: linear in the wind that the tuft feels. */
#define GRASS_DAMPING_PER_MPS 0.04f
/* The drag of the air grows with the square of the speed: half of what a shoot loses of its rate
 * per radian of its way. GRASS_DAMPING is the same loss for a swing of 30 degrees: a drag k has
 * the effect of the damping 4 k A / (3 pi) in a swing of A rad. Wider swings lose more. */
#define GRASS_DRAG_PER_RAD 0.675f
#define GRASS_MAX_LEAN_RAD 1.45f /* the shoot lies on the ground */
#define GRASS_M_PER_CM 0.01f
#define GRASS_KG_M3 800.0f   /* fresh: mostly water, with some air in it */
#define GRASS_TALLEST_M 1.0f /* no blade reaches further than this from its foot */

typedef enum {
    GRASS_ZOYSIA,   /* shiba, Zoysia japonica: short dense turf */
    GRASS_IMPERATA, /* chigaya, Imperata cylindrica: knee to hip high meadow */
    GRASS_SPECIES_COUNT
} GrassSpecies;

/* The small eddies that the wind field is too coarse for: what they add to the wind at a cell, in
 * parts of its usual size. Mean 0, spread 1. The pattern repeats every GRASS_EDDY_CELLS. */
enum { GRASS_EDDY_CELLS = 64 }; /* a power of 2 */
typedef struct {
    float at[GRASS_EDDY_CELLS][GRASS_EDDY_CELLS]; /* [iy][ix] */
} GrassEddies;

/* Something solid that stands or moves in the grass, as grass meets it: a ball, or a post with a
 * round lower end that is taller than any grass. */
typedef struct {
    Vec2 at_m; /* its axis */
    Vec3 vel_mps;
    float centre_up_m; /* of the ball or the round end, over the ground under it */
    Vec2 slope;        /* of that ground */
    float radius_m;
    bool is_post;
} GrassObstacle;

typedef struct {              /* the last tread on a cell, for as long as it goes on */
    uint32_t from_step, step; /* the first and the last one; 0: never */
    float covered;            /* the largest share of the cell that it covered so far */
    /* for the picture: when it laid some more shoots, and the share that was down then */
    uint32_t falls_from_step;
    float down_before;
} GrassTrodden;

enum { GRASS_MAX_OBSTACLES = 64 }; /* a bit each in a uint64_t */
enum { GRASS_PATH_STEPS = 32 };    /* a power of 2 */

typedef struct { /* where an obstacle was in an earlier step */
    Vec2 at_m;
    float centre_up_m;
} GrassPlace;

typedef struct {
    float min_length_m, max_length_m; /* full-grown shoots, from the poorest to the best spot */
    float shoots_per_m2, section_m2;  /* where they cover the ground; one shoot cut across */
} GrassSpeciesRow;

/* What a blade cut in the last step: for whoever makes its sound. All 0 when it cut nothing. */
typedef struct {
    Vec3 at; /* the middle of it, by the energy */
    float shoots, kg;
    float energy_j; /* that it took out of the blade */
} GrassMown;

typedef struct {
    GroundGrid *grid; /* borrowed for as long as the grass lives */
    uint32_t seed;
    /* owned ground fields, 7 bytes per cell in all; a bare cell is 0 in the first four */
    uint8_t *species;       /* GrassSpecies */
    uint8_t *cover;         /* share of the cell under grass, 255 = all of it */
    uint8_t *length_cm;     /* of the longest shoots as they stand */
    uint8_t *max_length_cm; /* full-grown at this spot */
    uint8_t *lying;         /* how many of the shoots are trodden flat: grass_lying_level */
    uint8_t *lying_way;     /* and which way they lie: grass_way_code */
    uint8_t *wear;          /* what treading has taken from the cover, 255 = all of it */
    uint32_t fields_hash;   /* of the four fields when grass_fields_changed was called last */
    bool is_sown;           /* false: bare ground everywhere, and no step to take */
    /* the sway of the active rect: owned, GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS floats each,
     * the rect's south-west cell first; index with grass_sway_index */
    GroundRect sway_rect;
    float *lean_x, *lean_y; /* rad */
    float *rate_x, *rate_y; /* rad/s */
    /* rad; whoever writes a target keeps it within GRASS_MAX_LEAN_RAD: a tuft that is held in the
     * ground never comes to rest */
    float *target_x, *target_y;
    float *air_mps;      /* the wind at the tuft, which damps its sway */
    GrassEddies *eddies; /* owned; from the seed */
    float *scratch;
    /* what the bodies of the last step were, for the picture */
    GrassObstacle obstacles[GRASS_MAX_OBSTACLES];
    int32_t obstacle_count;
    /* and where they were in the steps before it: [step % GRASS_PATH_STEPS] */
    GrassPlace path[GRASS_PATH_STEPS][GRASS_MAX_OBSTACLES];
    int32_t path_count[GRASS_PATH_STEPS];
    GrassTrodden *trodden; /* owned, one per awake cell (grass_bodies.c) */
    uint32_t step;         /* of grass_step_bodies */
    uint32_t trail_hash;   /* of every tread and cut so far, also on ground that sleeps now */
    GrassMown mown;        /* by grass_step_cuts */
} Grass;

typedef struct { /* a tuft's motion */
    Vec2 lean_rad, rate_rad_s;
} GrassSway;

extern const GrassSpeciesRow GRASS_SPECIES[GRASS_SPECIES_COUNT];

/* Bare ground until grass_sow. The grass becomes a layer of the grid and must not move from here
 * on. False (with a message) when out of memory or of layers; then nothing is held. */
MUST_CHECK bool grass_init(Grass *grass, GroundGrid *grid, uint32_t seed);
void grass_shutdown(Grass *grass); /* safe on a zeroed Grass and when called twice */
/* no grass in this cell (ground_index) any more */
static inline void grass_make_bare(Grass *grass, int32_t i) {
    grass->species[i] = grass->cover[i] = grass->length_cm[i] = grass->max_length_cm[i] = 0;
}
/* For whoever writes tufts outside the active rect (sowing, a cut or a fire far away): works out
 * fields_hash anew, 20 ms on the island. Changes inside the active rect are seen without it. */
void grass_fields_changed(Grass *grass);
/* Brings the sway to the active rect: for whoever writes targets, before it does. Does nothing when
 * it is there already. */
void grass_follow_ground(Grass *grass);
/* one step of the sway; call it after ground_step, whose active rect it follows */
void grass_step(Grass *grass, float dt_s);
uint32_t grass_hash(const Grass *grass);

/* The first bending mode of a cantilever goes with thickness / length^2. Shoots of one shape are
 * thick in proportion to their full length, and a cut one keeps its thickness: a full-grown tuft
 * sways at GRASS_SWAY_MPS / length, one cut to half its length four times as fast. */
static inline float grass_frequency_rad_s(float length_m, float max_length_m) {
    const float w = TAU_F * GRASS_SWAY_MPS * max_length_m / (length_m * length_m + 1e-6f);
    const float limited = w < TAU_F * GRASS_MAX_HZ ? w : TAU_F * GRASS_MAX_HZ;
    return limited > TAU_F * GRASS_MIN_HZ ? limited : TAU_F * GRASS_MIN_HZ;
}

/* cell must be in grass->sway_rect */
static inline int32_t grass_sway_index(const Grass *grass, GroundCell cell) {
    assert(ground_rect_contains(grass->sway_rect, cell));
    return (cell.ix - grass->sway_rect.ix0) + (cell.iy - grass->sway_rect.iy0) * GROUND_ACTIVE_COLS;
}

/* of the marks in grass->trodden: a cell's place modulo the size of the awake ground, so that they
 * stay put when it moves */
static inline int32_t grass_mark_index(GroundCell cell) {
    const int32_t row = cell.iy % GROUND_ACTIVE_ROWS, col = cell.ix % GROUND_ACTIVE_COLS;
    return (row < 0 ? row + GROUND_ACTIVE_ROWS : row) * GROUND_ACTIVE_COLS +
           (col < 0 ? col + GROUND_ACTIVE_COLS : col);
}

/* at rest where the ground sleeps */
static inline GrassSway grass_sway_at(const Grass *grass, GroundCell cell) {
    if (!ground_rect_contains(grass->sway_rect, cell)) {
        return (GrassSway){ { 0, 0 }, { 0, 0 } };
    }
    int32_t i = grass_sway_index(grass, cell);
    return (GrassSway){ { grass->lean_x[i], grass->lean_y[i] },
                        { grass->rate_x[i], grass->rate_y[i] } };
}
#endif
