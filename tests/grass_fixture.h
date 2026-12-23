/* grass_fixture: hands on the sway of the awake grass, for tests and the bench. In the game only
 * the wind and what else pushes grass write a target, and nothing writes a lean. */
#ifndef GRASS_FIXTURE_H
#define GRASS_FIXTURE_H
#include <string.h>

#include "grass.h"

#define AWAKE_TUFTS (GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS)

static inline void fill_tufts(float *field, float value) {
    for (int32_t i = 0; i < AWAKE_TUFTS; i++) {
        field[i] = value;
    }
}

/* bends every awake tuft to this lean, at rest */
static inline void grass_pluck(Grass *grass, Vec2 lean_rad) {
    fill_tufts(grass->lean_x, lean_rad.x);
    fill_tufts(grass->lean_y, lean_rad.y);
    fill_tufts(grass->rate_x, 0);
    fill_tufts(grass->rate_y, 0);
}

/* what every awake tuft is held at, until the wind says otherwise */
static inline void grass_set_target(Grass *grass, Vec2 lean_rad) {
    fill_tufts(grass->target_x, lean_rad.x);
    fill_tufts(grass->target_y, lean_rad.y);
}

/* every tuft of the ground the same */
static inline void plant_evenly(Grass *grass, uint8_t length_cm, uint8_t max_length_cm) {
    const size_t cells = (size_t)grass->grid->cols * (size_t)grass->grid->rows;
    memset(grass->species, GRASS_IMPERATA, cells);
    memset(grass->cover, 255, cells);
    memset(grass->length_cm, length_cm, cells);
    memset(grass->max_length_cm, max_length_cm, cells);
}
#endif
