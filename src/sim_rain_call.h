/* sim_rain_call: her power over the rain. She holds her sword up to the sky (ACT_CALL_RAIN): a gust
 * comes, it thunders once in the clouds, they close over her and it pours. It rains on for a while
 * after she lowers the blade, then the weather that was before comes back. Lowered before a drop
 * has fallen, the clouds go again at once. */
#ifndef SIM_RAIN_CALL_H
#define SIM_RAIN_CALL_H
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"

struct Sim;

typedef struct {
    bool is_raised;    /* the blade, up there */
    float stays_s;     /* so long the rain she called still falls; 0: none is hers */
    Atmosphere before; /* whose hold comes back */
} RainCall;

/* after the sword of the step */
void sim_rain_call_step(struct Sim *sim);
uint32_t rain_call_hash(uint32_t hash, const RainCall *call); /* `hash` while no rain is hers */
#endif
