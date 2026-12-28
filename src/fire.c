#include "fire.h"

#include <math.h>

#include "fnv.h"

#define KG_PER_M 28.0f       /* of wood for each metre of half its breadth: a campfire has 10 kg */
#define BURNS_KG_PER_S 0.02f /* TASTE: some ten times too fast, so that one sees it burn down */
#define CATCHES_S 1.2f       /* flames follow the heat that late */
#define FLARES 1.35f
#define EMBERS_LEFT 0.10f /* under wood the coals live through any rain */
/* a downpour brings it down to a third in a quarter of a minute */
#define WETS_PER_MM 0.014f
#define DRIES_PER_S 0.055f
#define HISSES_AT_MM_H 8.0f
#define DUSK_SUN_Z 0.20f /* the sine of the height of the sun, about an hour before it sets */

Fire *fires_add(Fires *fires, Vec3 at, float wide_m) {
    if (fires->count >= FIRES_MAX) {
        return NULL;
    }
    const float wood_kg = KG_PER_M * wide_m;
    Fire *fire = &fires->all[fires->count++];
    *fire = (Fire){ .at = at,
                    .wide_m = wide_m,
                    .full_kg = wood_kg,
                    .wood_kg = wood_kg,
                    .burns = 1,
                    .fed_steps = INT32_MAX };
    return fire;
}

void fire_feed(Fire *fire) {
    fire->wood_kg += FIRE_LOG_KG;
    fire->fed_steps = 0;
}

void fires_tend(Fires *fires, float sun_z, bool at_once) {
    for (int32_t i = 0; i < fires->count; i++) {
        Fire *fire = &fires->all[i];
        fire->is_out = fire->is_for_night && sun_z > DUSK_SUN_Z;
        if (fire->is_for_night && at_once) {
            fire->burns = fire->is_out ? 0 : 1;
        }
    }
}

void fires_step(Fires *fires, float rain_mm_h, float dt_s) {
    for (int32_t i = 0; i < fires->count; i++) {
        Fire *fire = &fires->all[i];
        const float wets = WETS_PER_MM * rain_mm_h * (1 - fire->wet);
        fire->wet = clampf(fire->wet + (wets - DRIES_PER_S * fire->wet) * dt_s, 0, 1);
        const float fed = fminf(sqrtf(fire->wood_kg / fire->full_kg), FLARES);
        const float coals = fminf(fire->wood_kg, 1) * EMBERS_LEFT;
        const float heat =
            fire->is_out ? 0 : fmaxf(fed * (1 - fire->wet) * (1 - fire->wet), coals);
        fire->burns += (heat - fire->burns) * fminf(dt_s / CATCHES_S, 1);
        if (!fire->is_kept) {
            fire->wood_kg = fmaxf(fire->wood_kg - BURNS_KG_PER_S * fire->burns * dt_s, 0);
        }
        fire->hisses = fminf(rain_mm_h / HISSES_AT_MM_H, 1) * fminf(4 * fire->burns, 1);
        fire->fed_steps += fire->fed_steps < INT32_MAX;
    }
}

uint32_t fires_hash(uint32_t hash, const Fires *fires) {
    for (int32_t i = 0; i < fires->count; i++) {
        const float state[] = { fires->all[i].wood_kg, fires->all[i].wet, fires->all[i].burns };
        hash = fnv1a_bytes(hash, state, sizeof state);
    }
    return hash;
}
