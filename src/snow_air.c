#include "snow_air.h"

#include <math.h>

#include "physics_constants.h"
#include "snow_moved.h"

#define PACKED 0.55f /* a heap takes less room than the slab it was; estimated */
#define LANDS_WIDE_M 0.45f
#define BURSTS_SHARE 0.16f

void snow_air_puff(SnowAir *air, SnowPuff puff) {
    puff.step = air->step;
    air->puffs[air->puffed++ % SNOW_PUFFS] = puff;
}

void snow_air_lump(SnowAir *air, SnowLump lump) {
    const float high_m = fmaxf(lump.at.z - lump.ground_m, 0), up_mps = lump.mps.z;
    lump.lands_s =
        (up_mps + sqrtf(up_mps * up_mps + 2 * GRAVITY_MPS2 * high_m)) / GRAVITY_MPS2;
    lump.step = air->step;
    air->lumps[air->broke++ % SNOW_LUMPS] = lump;
}

void snow_air_thud(SnowAir *air, SnowThud thud) {
    air->thuds[air->thudded++ % SNOW_THUDS] = thud;
}

void snow_air_step(SnowAir *air, Snow *snow) {
    air->step++;
    for (uint32_t i = 0; i < snow_air_kept(air->broke, SNOW_LUMPS); i++) {
        SnowLump *lump = &air->lumps[i];
        if (lump->is_down || (float)(air->step - lump->step) * SIM_DT_S < lump->lands_s) {
            continue;
        }
        lump->is_down = true;
        const Vec3 at = { lump->at.x + lump->mps.x * lump->lands_s,
                          lump->at.y + lump->mps.y * lump->lands_s, lump->ground_m };
        const float m3 = 8 * lump->half_m.x * lump->half_m.y * lump->half_m.z;
        snow_moved_pile(snow, (Vec2){ at.x, at.y }, PACKED * m3, LANDS_WIDE_M);
        snow_air_puff(air, (SnowPuff){ .at = at,
                                       .mps = { 0.25f * lump->mps.x, 0.25f * lump->mps.y, 0 },
                                       .ground_m = at.z,
                                       .share = BURSTS_SHARE,
                                       .wide_m = 0.3f,
                                       .bursts = true });
        snow_air_thud(air, (SnowThud){ at, m3 * snow->kg_per_m3, true });
    }
}
