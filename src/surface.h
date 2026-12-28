/* surface: what the ground is made of where something touches it. A table of
 * contact coefficients per material and a map of material ids over the world,
 * both borrowed and read-only; bodies and walkers sample it with
 * surface_material_at. Until a soil module supplies a real map, the whole
 * world is one row (surface_uniform), by default SURFACE_HARD_SOIL. */
#ifndef SURFACE_H
#define SURFACE_H
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

typedef struct {
    float friction;           /* Coulomb coefficient, sliding and static alike */
    float restitution;        /* normal speed after an impact / before it, 0..1 */
    float rolling_resistance; /* resisting torque / (normal force * radius) */
    float cut_j_per_m2; /* energy a blade needs for each square metre it lays open; 0: it cannot */
    bool is_trunk;      /* of a tree: a blade may cut it, but nothing else goes through */
} SurfaceProps;

typedef struct {
    const SurfaceProps *materials; /* one row per material id */
    const uint8_t *material_ids; /* cols * rows ids, row-major; cell (0, 0) starts at the origin */
    int32_t cols, rows;
    float cells_per_m;
} SurfaceQuery;

extern const SurfaceProps SURFACE_HARD_SOIL;
extern const SurfaceProps SURFACE_SHORT_GRASS;
extern const SurfaceProps SURFACE_WOOD;
extern const SurfaceProps SURFACE_BAMBOO; /* a hollow culm */
extern const SurfaceProps SURFACE_STONE;
extern const SurfaceProps SURFACE_CLAY; /* the wall of a jar: it breaks (jars.h) */
extern const SurfaceProps SURFACE_PAPER; /* on a lattice; screens.c knows what a cut costs */

typedef struct { /* what a wooden thing is to a blade */
    float share;   /* of a cut straight through all that is solid of it, so much is wood, 0..1 */
    float kg_per_m3;
    float thick_m; /* of the boards and beams, through which most of the way of a cut goes */
} Timber;
SurfaceProps surface_of_timber(const Timber *timber);

/* every point of the world is `props`, which must outlive the query */
SurfaceQuery surface_uniform(const SurfaceProps *props);

/* it can be cut, and for less than solid wood: only its wall is there. A culm that is notched needs
 * still less. */
static inline bool surface_is_hollow(const SurfaceProps *of) {
    return of->cut_j_per_m2 > 0 && of->cut_j_per_m2 < SURFACE_WOOD.cut_j_per_m2;
}

/* inline: sampled per contact by the body step. x, y finite, metres. */
static inline uint8_t surface_material_at(const SurfaceQuery *q, float x, float y) {
    int32_t col = (int32_t)clampf(x * q->cells_per_m, 0, (float)(q->cols - 1));
    int32_t row = (int32_t)clampf(y * q->cells_per_m, 0, (float)(q->rows - 1));
    return q->material_ids[col + row * q->cols];
}
#endif
