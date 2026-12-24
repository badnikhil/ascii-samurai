/* surroundings: what lies around her, metre by metre, as far as rain and small water are heard one
 * by one. A map that goes with her: only the strips that come in are asked for, and a few squares
 * a step again, so that a new thing is noticed within seconds. */
#ifndef SURROUNDINGS_H
#define SURROUNDINGS_H
#include "footing.h"
#include "sim.h"

#define SURROUNDINGS_SIDE 24 /* metres and squares; her square is the one after the middle */

typedef enum {
    AROUND_GRASS,
    AROUND_SOIL, /* and sand */
    AROUND_STONE,
    AROUND_ROOF, /* wide and over her head */
    AROUND_TREE, /* narrow and over her head: a trunk, a tall post */
    AROUND_POND, /* water that is not the sea */
    AROUND_SEA,
    AROUND_KINDS
} AroundKind;

typedef struct {
    bool is_known;
    int32_t west_m, south_m; /* the corner of the map */
    int32_t next_again;
    uint8_t kind[SURROUNDINGS_SIDE][SURROUNDINGS_SIDE]; /* row and column: north and east modulo the
                                                           side */
} Surroundings;

/* after each step; zeroed before the first. paved_at: NULL for none */
void surroundings_follow(Surroundings *around, const Sim *sim, PavedAt paved_at, Vec2 at_m);
/* of the square of the map with that corner */
static inline AroundKind surroundings_kind(const Surroundings *around, int32_t x_m, int32_t y_m) {
    const uint32_t col = (uint32_t)x_m % SURROUNDINGS_SIDE, row = (uint32_t)y_m % SURROUNDINGS_SIDE;
    return (AroundKind)around->kind[row][col];
}
#endif
