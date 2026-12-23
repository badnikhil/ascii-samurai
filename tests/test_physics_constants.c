#include <math.h>

#include "check.h"
#include "physics_constants.h"
#include "world.h"

#define STANDARD_ATMOSPHERE_PA 101325.0f
#define DIATOMIC_HEAT_RATIO 1.4f

TEST(physical_constants_agree_with_each_other) {
    /* sound speed of an ideal diatomic gas: sqrt(1.4 p / rho) at one atmosphere */
    float sound_from_density =
        sqrtf(DIATOMIC_HEAT_RATIO * STANDARD_ATMOSPHERE_PA / AIR_DENSITY_KGM3);
    /* 343 m/s (20 C) is within 1 % of sqrt(1.4 p / rho) = 340.3 m/s (15 C) */
    CHECK_NEAR(SOUND_SPEED_MPS / sound_from_density, 1, 0.01f);
    /* capillary length of water, sqrt(sigma / (rho g)): 2.72 mm */
    float capillary_m = sqrtf(WATER_SURFACE_TENSION_NPM / (WATER_DENSITY_KGM3 * GRAVITY_MPS2));
    /* the capillary length of water is 2.72 mm */
    CHECK_NEAR(capillary_m, 2.72e-3f, 0.02e-3f);
    /* water is 816 x air */
    CHECK_NEAR(WATER_DENSITY_KGM3 / AIR_DENSITY_KGM3, 816.3f, 0.5f);
}
