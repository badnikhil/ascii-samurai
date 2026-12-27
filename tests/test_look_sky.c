/* the brightness of the sky of the 3D picture over the hours */
#include "check.h"

#include "look_sky.h"
#include "scene.h"

TEST(sky_darkens_with_every_step_that_the_sun_sinks) {
    CHECK_NEAR(look_sky_level(-0.5f), 0, 0); /* the sun is 30 degrees down */
    for (float z = -0.30f; z < 0.98f; z += 0.01f) {
        CHECK(look_sky_level(z + 0.01f) > look_sky_level(z));
        CHECK(look_sky_level(z + 0.01f) - look_sky_level(z) < 0.02f); /* and no jump */
    }
}

TEST(nothing_falls_out_of_an_open_sky) {
    CHECK_NEAR(look_sky_closed(0.5f, 0), 0, 0); /* a fair day */
    CHECK_NEAR(look_sky_closed(0.92f, 0), 1, 0); /* an overcast one (climate.c) */
    CHECK_NEAR(look_sky_closed(0.5f, 2), 1, 0);  /* snow is held over a sky that has not closed yet */
}

/* the sun must not drop while he looks at it; afterwards the days run as before */
TEST(clock_nearly_stands_while_he_looks_up) {
    static Scene scene;
    const SceneConfig config = { .sim = { .seed = 1 }, .view = VIEW_WORLD, .cells_per_metre = 16 };
    REQUIRE(scene_init(&scene, &config));
    const float usual = scene.sim.clock.time_scale;
    Input in = input_neutral();
    in.held[ACT_LOOK_UP] = true;
    for (int32_t i = 0; i < 180; i++) {
        scene_step(&scene, &in);
    }
    CHECK(scene.sim.clock.time_scale < 0.1f * usual);
    in.held[ACT_LOOK_UP] = false;
    for (int32_t i = 0; i < 300; i++) {
        scene_step(&scene, &in);
    }
    CHECK_NEAR(scene.sim.clock.time_scale, usual, 0);
    scene_shutdown(&scene);
}
