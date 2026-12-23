#include "test_math.h"

#include <math.h>

#include "check.h"
#include "physics_constants.h"
#include "world.h"

#define STANDARD_ATMOSPHERE_PA 101325.0f
#define DIATOMIC_HEAT_RATIO 1.4f

static int32_t test_physical_constants_agree_with_each_other(void);

int32_t test_physics_constants_run(void) {
    return test_physical_constants_agree_with_each_other();
}

static int32_t test_physical_constants_agree_with_each_other(void) {
    int32_t failures = 0;
    /* sound speed of an ideal diatomic gas: sqrt(1.4 p / rho) at one atmosphere */
    float sound_from_density =
        sqrtf(DIATOMIC_HEAT_RATIO * STANDARD_ATMOSPHERE_PA / AIR_DENSITY_KGM3);
    CHECK(fabsf(SOUND_SPEED_MPS / sound_from_density - 1) < 0.01f,
          "343 m/s (20 C) is within 1 % of sqrt(1.4 p / rho) = 340.3 m/s (15 C)");
    /* capillary length of water, sqrt(sigma / (rho g)): 2.72 mm */
    float capillary_m = sqrtf(WATER_SURFACE_TENSION_NPM / (WATER_DENSITY_KGM3 * GRAVITY_MPS2));
    CHECK(fabsf(capillary_m - 2.72e-3f) < 0.02e-3f, "the capillary length of water is 2.72 mm");
    CHECK(fabsf(WATER_DENSITY_KGM3 / AIR_DENSITY_KGM3 - 816.3f) < 0.5f, "water is 816 x air");
    return failures;
}
