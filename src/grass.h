/* grass: what grows on the ground grid, and how it sways. Each 0.25 m cell holds one tuft: which
 * grass it is, how much of the cell it covers, how long its shoots are and how long they get. That
 * is stored for the whole ground, a byte each. The sway (lean and lean rate) is only alive around
 * the hero: it is kept for the active rect, in floats, and moves along with it. Grass outside
 * stands still at its rest lean, so a tile that wakes has nothing to catch up.
 *
 * A tuft is one damped cantilever whose state is the lean of its shoots, the angle between
 * vertical and the line from foot to tip, as a vector (east, north) in radians:
 *     lean'' = -w^2 (lean - target) - 2 GRASS_DAMPING w lean',  w = grass_frequency_rad_s
 * The target is what outside forces hold the tuft at; whoever pushes grass writes it before
 * grass_step. The single blades that are drawn come from grass_blade.h. */
#ifndef GRASS_H
#define GRASS_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "ground.h"
#include "must_check.h"
#include "terrain.h"
#include "vec.h"

/* Frequency times length of an uncut shoot, m/s. Cereals, which are about as tall as Imperata, sway
 * at 0.6 to 0.9 Hz when plucked and at 1.37 Hz on average in a field; 0.8 is 1.1 Hz at 0.7 m. */
#define GRASS_SWAY_MPS 0.8f
/* short stubble is stiffer than this, but a 1/60 s step follows no faster sway */
#define GRASS_MAX_HZ 6.0f
#define GRASS_MIN_HZ 0.3f
/* of critical. A leaf that swings 30 degrees through still air loses about this much to drag */
#define GRASS_DAMPING 0.30f
#define GRASS_MAX_LEAN_RAD 1.45f /* the shoot lies on the ground */
#define GRASS_M_PER_CM 0.01f

typedef enum {
    GRASS_ZOYSIA,   /* shiba, Zoysia japonica: short dense turf */
    GRASS_IMPERATA, /* chigaya, Imperata cylindrica: knee to hip high meadow */
    GRASS_SPECIES_COUNT
} GrassSpecies;

typedef struct {
    float min_length_m, max_length_m; /* full-grown shoots, from the poorest to the best spot */
    float shoots_per_m2;              /* under full cover: what the wind pushes on */
} GrassSpeciesRow;

typedef struct {
    const GroundGrid *grid; /* borrowed for as long as the grass lives */
    uint32_t seed;
    /* owned ground fields, 4 bytes per cell in all; a bare cell is 0 in each */
    uint8_t *species;       /* GrassSpecies */
    uint8_t *cover;         /* share of the cell under grass, 255 = all of it */
    uint8_t *length_cm;     /* of the shoots as they stand */
    uint8_t *max_length_cm; /* full-grown at this spot */
    uint32_t sown_hash;     /* of the four fields as grass_sow left them */
    bool is_sown;           /* false: bare ground everywhere, and no step to take */
    /* the sway of the active rect: owned, GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS floats each,
     * the rect's south-west cell first; index with grass_sway_index */
    GroundRect sway_rect;
    float *lean_x, *lean_y;     /* rad */
    float *rate_x, *rate_y;     /* rad/s */
    float *target_x, *target_y; /* rad, at most GRASS_MAX_LEAN_RAD long */
    float *scratch;
} Grass;

typedef struct { /* a tuft's motion */
    Vec2 lean_rad, rate_rad_s;
} GrassSway;

extern const GrassSpeciesRow GRASS_SPECIES[GRASS_SPECIES_COUNT];

/* Bare ground until grass_sow. False (with a message) when out of memory; then nothing is held. */
MUST_CHECK bool grass_init(Grass *grass, const GroundGrid *grid, uint32_t seed);
void grass_shutdown(Grass *grass); /* safe on a zeroed Grass and when called twice */
/* Covers the whole ground with a wild meadow, full-grown: tall and short stretches, clumps and
 * bare patches, the same for the same seed. Nothing grows below sea level or on rock-steep
 * slopes. Call it once the terrain has its shape. */
void grass_sow(Grass *grass, const Terrain *terrain);
/* one step of the sway; call it after ground_step, whose active rect it follows */
void grass_step(Grass *grass, float dt_s);
void grass_pluck(Grass *grass, Vec2 lean_rad); /* bends every awake tuft to this lean, at rest */
void grass_set_target(Grass *grass, Vec2 lean_rad); /* what every awake tuft is held at */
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
    return (cell.ix - grass->sway_rect.ix0) + (cell.iy - grass->sway_rect.iy0) * GROUND_ACTIVE_COLS;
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

/* how high the tuft under pos reaches as it leans now; 0 on bare ground */
static inline float grass_height_at(const Grass *grass, Vec2 pos) {
    Vec2 lean = grass_sway_at(grass, ground_cell_of(pos)).lean_rad;
    float length_m = (float)grass->length_cm[ground_index_at(grass->grid, pos)] * GRASS_M_PER_CM;
    return length_m * cosf(vec2_len(lean));
}

/* share of the ground under grass, 0..1 */
static inline float grass_cover_at(const Grass *grass, Vec2 pos) {
    return (float)grass->cover[ground_index_at(grass->grid, pos)] / 255.0f;
}
#endif
