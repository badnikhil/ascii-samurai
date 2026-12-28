/* sim_rain_call: her power over the rain, on one key (ACT_CALL_RAIN).
 *
 * While none falls she holds her sword up to the sky: a gust comes and the clouds close over her
 * while the blade rises. As it is up one bolt comes down to its point, which does her no harm, and
 * with it the rain. It rains on for a while after she lowers the blade, then the weather that was
 * before comes back. Lowered before the bolt, the clouds go again.
 *
 * While any rain falls, hers or not, she sweeps the blade down and aside: the rain thins out within
 * two seconds, the clouds part from above her outward, and thunder rolls away once, far off. The
 * sky stays clear for a while, then the weather goes on. Let go before the sweep is through,
 * nothing changes. */
#ifndef SIM_RAIN_CALL_H
#define SIM_RAIN_CALL_H
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"

struct Sim;

typedef struct {
    bool is_raised;    /* the blade, up there or on its way */
    bool has_struck;   /* the bolt, since it was raised */
    bool is_swept;     /* the blade is through its sweep, and still held there */
    bool has_ended;    /* she swept the rain away, and the clear sky is still hers */
    float ended_s;     /* so long ago */
    float stays_s;     /* so long the weather is still what she made it; 0: it is not hers */
    Atmosphere before; /* whose hold comes back */
} RainCall;

/* after the sword of the step */
void sim_rain_call_step(struct Sim *sim);
/* so far round her the clouds have parted, metres at their height; 0: she did not part them */
float rain_call_parted_m(const RainCall *call);
/* what covers the sky right over her while they part, when `cover` is that of the whole sky */
float rain_call_cover_over_her(const RainCall *call, float cover);
uint32_t rain_call_hash(uint32_t hash, const RainCall *call); /* `hash` while no weather is hers */
#endif
