/* the brightness of the sky of the 3D picture over the hours */
#include "check.h"

#include "look_sky.h"

TEST(sky_darkens_with_every_step_that_the_sun_sinks) {
    CHECK_NEAR(look_sky_level(-0.5f), 0, 0); /* the sun is 30 degrees down */
    for (float z = -0.30f; z < 0.98f; z += 0.01f) {
        CHECK(look_sky_level(z + 0.01f) > look_sky_level(z));
        CHECK(look_sky_level(z + 0.01f) - look_sky_level(z) < 0.02f); /* and no jump */
    }
}
