#include "thrown_water.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

#define SPREADS 0.11f /* of its speed, to every side; by eye */
#define HOT_FROM 0.05f

float throw_least_mps(Vec3 from, Vec3 to, Vec3 *out_way) {
    const Vec2 along = { to.x - from.x, to.y - from.y };
    const float far_m = fmaxf(vec2_len(along), 1e-3f), up_m = to.z - from.z;
    const float straight_m = hypotf(far_m, up_m);
    const Vec2 to_it = vec2_scale(along, 1 / far_m);
    /* halfway between straight at it and straight up */
    *out_way = vec3_norm((Vec3){ to_it.x * far_m, to_it.y * far_m, up_m + straight_m });
    return sqrtf(GRAVITY_MPS2 * (up_m + straight_m));
}

void thrown_water_leave(ThrownWater *water, Vec3 from, Vec3 vel_mps, float kg) {
    const uint32_t own = hash_u32(water->thrown + 1);
    const float mps = SPREADS * vec3_len(vel_mps);
    const Vec3 aside = { mps * (2 * hash_unit(0, 1, own) - 1), mps * (2 * hash_unit(0, 2, own) - 1),
                         mps * (2 * hash_unit(0, 3, own) - 1) };
    water->all[water->thrown++ % WATER_LUMPS_MAX] =
        (WaterLump){ .at = from, .vel_mps = vec3_add(vel_mps, aside), .kg = kg };
}

void thrown_water_step(ThrownWater *water, RoofFires *fires, const RoofFireAround *around,
                       const Terrain *terrain, float dt_s) {
    water->hisses = false;
    for (int32_t i = 0; i < WATER_LUMPS_MAX && water->thrown > 0; i++) {
        WaterLump *lump = &water->all[i];
        if (lump->kg <= 0) {
            lump->landed_s += lump->landed_s > 0 ? dt_s : 0;
            lump->landed_s = lump->landed_s < WATER_STEAMS_S ? lump->landed_s : 0;
            continue;
        }
        lump->vel_mps.z -= GRAVITY_MPS2 * dt_s;
        const float was_m = lump->at.z;
        lump->at = vec3_add(lump->at, vec3_scale(lump->vel_mps, dt_s));
        const Vec2 at = { lump->at.x, lump->at.y };
        const float roof_m = roof_fires_cover_m(fires, around->village, at);
        if (lump->at.z < roof_m && was_m > roof_m - 0.5f) { /* not from below the eaves */
            const Vec3 on = { at.x, at.y, roof_m };
            water->on_roofs_kg += lump->kg;
            lump->at = on;
            lump->landed_s = dt_s;
            lump->steams = roof_fires_douse(fires, around, on, lump->kg);
            if (lump->steams > HOT_FROM) {
                water->hisses = true;
                water->hissed_at = on;
            }
            lump->kg = 0;
        } else if (lump->at.z < terrain_height(terrain, at.x, at.y)) {
            lump->kg = 0;
        }
    }
}

uint32_t thrown_water_hash(uint32_t hash, const ThrownWater *water) {
    return water->thrown > 0
               ? fnv1a_bytes(hash, &water->on_roofs_kg, sizeof water->on_roofs_kg)
               : hash;
}
