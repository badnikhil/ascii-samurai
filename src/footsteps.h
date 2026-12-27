/* footsteps: the sound of her feet. Each time a foot of the gait comes down there is one sound: of
 * its heel, and then a second one of its ball as the sole lies flat, or of the whole sole at once,
 * as mostly when she runs. Where a slope is too steep to hold her they scrape. How hard: the mass
 * that a foot stops, and how fast her body comes down on it. Of what sort: what is under it, and
 * the grass on that. */
#ifndef FOOTSTEPS_H
#define FOOTSTEPS_H
#include "ears.h"
#include "footing.h"
#include "sim.h"

typedef struct {
    Rng rng; /* no two steps are quite alike */
    bool is_down[SIDE_COUNT], is_flat[SIDE_COUNT];
    bool man_is_down[FIGHTERS_MAX][SIDE_COUNT]; /* of those who fight her */
    float falls_mps; /* in the air: how fast she came down in the last step */
    int32_t scrape_in_steps;
} Footsteps;

void footsteps_init(Footsteps *steps, const Sim *sim); /* she stands already: no sound */
/* after each step of the simulation; paved_at: NULL for none */
void footsteps_hear(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                    SoundStep *out);
#endif
