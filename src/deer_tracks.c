/* what a herd does to the grass: its legs part it and its hooves tread on it */
#include "clock.h"
#include "deer.h"
#include "physics_constants.h"

/* ---- the grass ---- */

#define LEG_RADIUS_M 0.03f
#define HOOF_HALF_M 0.03f
#define HOOF_M2 0.0016f

int32_t deer_legs_in_grass(const DeerHerd *herd, BodyProxy out_legs[DEER_GRASS_PARTS]) {
    int32_t count = 0;
    if (herd->asleep_s > 0) {
        return 0;
    }
    for (int32_t i = 0; i < herd->count; i++) {
        const DeerGait *gait = &herd->deer[i].gait;
        for (int32_t k = 0; k < HOOF_COUNT; k++) {
            const int32_t knee = deer_leg_joint(k, LEG_LOWER), hoof = deer_leg_joint(k, LEG_HOOF);
            const Vec3 now = vec3_lerp(gait->pose.at[hoof], gait->pose.at[knee], 0.5f);
            const Vec3 before = vec3_lerp(gait->prev.at[hoof], gait->prev.at[knee], 0.5f);
            out_legs[count++] =
                (BodyProxy){ .foot = { now.x, now.y, gait->pose.at[hoof].z },
                             .vel_mps = vec3_scale(vec3_sub(now, before), 1 / SIM_DT_S),
                             .radius_m = LEG_RADIUS_M,
                             .height_m = gait->shoulder_m };
        }
    }
    return count;
}

int32_t deer_treads(const DeerHerd *herd, GrassTread out_treads[DEER_GRASS_PARTS]) {
    int32_t count = 0;
    if (herd->asleep_s > 0) {
        return 0;
    }
    for (int32_t i = 0; i < herd->count; i++) {
        const Deer *deer = &herd->deer[i];
        /* its weight on the hooves that are down on average */
        const float bears_n =
            DEER_BUILD[deer->kind].mass_kg * GRAVITY_MPS2 / (HOOF_COUNT * deer->gait.duty);
        for (int32_t k = 0; k < HOOF_COUNT; k++) {
            const DeerHoof *hoof = &deer->gait.hoof[k];
            if (hoof->planted) {
                out_treads[count++] = (GrassTread){ .at_m = { hoof->at.x, hoof->at.y },
                                                    .way_mps = walker_vel(&deer->walker),
                                                    .half_width_m = HOOF_HALF_M,
                                                    .pressure_pa = bears_n / HOOF_M2 };
            }
        }
    }
    return count;
}
