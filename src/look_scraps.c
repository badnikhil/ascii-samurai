#include "look_scraps.h"

#include <math.h>

#include "hash.h"

#define FLIES_LEAST_S 2.5f
#define FLIES_MOST_S 6.0f
#define FALLS_MPS 0.9f /* a flake of charred cotton in still air */
#define RISES_MPS 2.6f /* in the hot air over the flames, */
#define RISES_S 0.7f   /* for so long */
#define YIELDS_S 0.18f /* so soon it goes as the air does */
#define FLUTTERS_MPS 0.7f
#define FLUTTERS_RADPS 7.0f
#define GROUND_ROUGH_M 0.03f
#define LIES_UP_M 0.03f

void scraps_throw(Scraps *scraps, Vec3 at_m) {
    const uint32_t own = hash_u32(++scraps->thrown);
    scraps->all[scraps->thrown % SCRAPS_MAX] =
        (Scrap){ .at_m = at_m,
                 .left_s = lerpf(FLIES_LEAST_S, FLIES_MOST_S, hash_unit(0, 1, own)),
                 .own = own };
}

void scraps_step(Scraps *scraps, const WindField *wind, const Terrain *terrain, float dt_s) {
    for (int32_t i = 0; i < SCRAPS_MAX; i++) {
        Scrap *scrap = &scraps->all[i];
        if (scrap->left_s <= 0) {
            continue;
        }
        scrap->left_s = fmaxf(scrap->left_s - dt_s, 0);
        scrap->age_s += dt_s;
        const float lies_m = terrain_height(terrain, scrap->at_m.x, scrap->at_m.y) + LIES_UP_M;
        if (scrap->at_m.z <= lies_m) {
            scrap->at_m.z = lies_m;
            continue;
        }
        const Vec2 blows =
            vec2_scale(wind_at_ref(wind, scrap->at_m.x, scrap->at_m.y),
                       wind_height_factor(scrap->at_m.z - lies_m + LIES_UP_M, GROUND_ROUGH_M));
        const float turn =
            FLUTTERS_RADPS * scrap->age_s + TAU_F * hash_unit(0, 2, scrap->own);
        const Vec3 air = { blows.x + FLUTTERS_MPS * cosf(turn),
                           blows.y + FLUTTERS_MPS * sinf(1.3f * turn),
                           RISES_MPS * expf(-scrap->age_s / RISES_S) - FALLS_MPS };
        scrap->mps = vec3_lerp(scrap->mps, air, fminf(dt_s / YIELDS_S, 1));
        scrap->at_m = vec3_add(scrap->at_m, vec3_scale(scrap->mps, dt_s));
    }
}
