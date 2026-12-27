/* sim_rain_call: her power over the rain. She holds her sword up to the sky (ACT_CALL_RAIN): a gust
 * comes and the clouds close over her while the blade rises. As it is up one bolt comes down to its
 * point, which does her no harm, and with it the rain. It rains on for a while after she lowers
 * the blade, then the weather that was before comes back. Lowered before the bolt, the clouds go
 * again. */
#ifndef SIM_RAIN_CALL_H
#define SIM_RAIN_CALL_H
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"

struct Sim;

typedef struct {
    bool is_raised;    /* the blade, up there or on its way */
    bool has_struck;   /* the bolt, since it was raised */
    float stays_s;     /* so long the rain she called still falls; 0: none is hers */
    Atmosphere before; /* whose hold comes back */
} RainCall;

/* after the sword of the step */
void sim_rain_call_step(struct Sim *sim);
uint32_t rain_call_hash(uint32_t hash, const RainCall *call); /* `hash` while no rain is hers */
#endif
