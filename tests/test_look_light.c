/* the light of the 3D picture by the hour, the clouds and the moon, without a graphics card */
#include "check.h"

#include <math.h>

#include "look_scene.h"
#include "scene.h"

typedef Scene Noon;

static bool noon_setup(Noon *fixture);
static void noon_teardown(Noon *fixture);

FIXTURE(Noon, noon_setup, noon_teardown)

TEST_F(Noon, clouds_take_the_blue_out_of_the_sky_and_hide_the_sun) {
    const Eye *eye = &fixture->eye;
    SkyLight sky = *sim_sky(&fixture->sim);
    const LookLight clear = look_light(&sky, eye, NIGHT_READABLE);
    sky = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&sky, eye, NIGHT_READABLE);
    CHECK(clear.zenith.b > 4 * clear.zenith.r);
    CHECK(closed.zenith.b < 1.3f * closed.zenith.r);
    CHECK(closed.zenith.b < clear.zenith.b);
}

/* under it rain shows against the grass: a quarter less than with the 1.0 of a white paper */
TEST_F(Noon, light_of_an_overcast_noon_is_dull) {
    SkyLight sky = *sim_sky(&fixture->sim);
    sky.sun_dir = (Vec3){ 0.2f, 0, 0.98f };
    sky = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&sky, &fixture->eye, NIGHT_READABLE);
    CHECK_NEAR(rgbf_luminance(closed.lit), 0.77, 0.04);
}

TEST_F(Noon, hour_is_told_by_the_colour_of_the_light) {
    const Eye *eye = &fixture->eye;
    SkyLight sky = *sim_sky(&fixture->sim);
    sky.sun_dir = (Vec3){ 0.2f, 0, 0.98f };
    const LookLight noon = look_light(&sky, eye, NIGHT_READABLE);
    sky.sun_dir = (Vec3){ 0.99f, 0, 0.12f };
    const LookLight evening = look_light(&sky, eye, NIGHT_READABLE);
    CHECK(evening.lit.r / evening.lit.b > 3 * noon.lit.r / noon.lit.b);
    CHECK(rgbf_luminance(evening.lit) > 4 * rgbf_luminance(evening.shade));
    CHECK_NEAR(noon.lamps, 0, 1e-6f);
    const SkyLight clouded = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&clouded, eye, NIGHT_READABLE);
    CHECK(closed.lit.r < closed.lit.b);
    sky = *sim_sky(&fixture->sim);
    sky.sun_dir = (Vec3){ 0.999f, 0, -0.04f }; /* it has set, and the eye still sees colours */
    sky.sun_lux = 0;
    const LookLight dusk = look_light(&sky, eye, NIGHT_READABLE);
    CHECK(rgbf_luminance(dusk.lit) < 0.7f * rgbf_luminance(evening.lit));
    CHECK_NEAR(dusk.lamps, 1, 1e-6f);
}

/* no meadow shines under a sky that has gone out: ever darker from noon to a night without a moon,
 * and what the full moon lights is far below the day and blue */
TEST_F(Noon, land_goes_dark_with_the_sky) {
    static const float SUN_Z[] = { 0.98f, 0.12f, -0.02f, -0.052f, -0.09f };
    const Vec3 no_moon = { 0, 0.6f, -0.8f };
    float last = 9, last_of_noon = 2;
    for (size_t i = 0; i < sizeof SUN_Z / sizeof SUN_Z[0]; i++) {
        const Vec3 sun = { sqrtf(1 - SUN_Z[i] * SUN_Z[i]), 0, SUN_Z[i] };
        const SkyLight sky = sky_light_from(sun, no_moon, 0);
        const LookLight light = look_light(&sky, &fixture->eye, NIGHT_DARK);
        CHECK(rgbf_luminance(light.lit) < 0.95f * last);
        CHECK(light.of_noon < last_of_noon);
        last = rgbf_luminance(light.lit);
        last_of_noon = light.of_noon;
    }
    const SkyLight night = sky_light_from((Vec3){ 0.6f, 0, -0.8f }, (Vec3){ 0, 0.6f, 0.8f }, 0);
    const LookLight moon = look_light(&night, &fixture->eye, NIGHT_DARK);
    CHECK(rgbf_luminance(moon.lit) < 1.0f);
    CHECK(moon.lit.b > 1.5f * moon.lit.g);
}

/* a full moon high in the sky while the sun goes down, a twentieth of a degree at a time */
TEST_F(Noon, nothing_flashes_when_the_moon_takes_over_from_the_sun) {
    const Eye *eye = &fixture->eye;
    LookLight last = { 0 };
    int32_t changes = 0;
    for (int32_t i = 0; i < 160; i++) {
        const float down = (float)i / 20 * PI_F / 180;
        const Vec3 sun = { cosf(down), 0, -sinf(down) }, moon = { -0.5f, 0, 0.866f };
        const SkyLight sky = sky_light_from(sun, moon, 0);
        const LookLight light = look_light(&sky, eye, NIGHT_DARK);
        if (i > 0) {
            CHECK_NEAR(rgbf_luminance(light.sky), rgbf_luminance(last.sky), 0.02f);
            CHECK_NEAR(light.sky.b, last.sky.b, 0.04f);
            CHECK_NEAR(rgbf_luminance(light.lit), rgbf_luminance(last.lit), 0.1f);
        }
        if (i > 0 && vec3_dot(light.to_light, last.to_light) < 0.9f) {
            changes++; /* only then may the way of the light jump */
            CHECK(light.shaded < 0.05f && last.shaded < 0.05f);
        }
        last = light;
    }
    CHECK_INT(changes, 1);
}

TEST_F(Noon, readable_night_keeps_a_share_of_the_light_without_a_moon) {
    const SkyLight sky = sky_light_from((Vec3){ 0.6f, 0, -0.8f }, (Vec3){ 0, 0.6f, -0.8f }, 0);
    const Eye eye = eye_used_to(&sky);
    CHECK_NEAR(look_light(&sky, &eye, NIGHT_DARK).least, 0, 1e-6f);
    CHECK(look_light(&sky, &eye, NIGHT_READABLE).least > 0.4f);
    const SkyLight noon = *sim_sky(&fixture->sim);
    CHECK_NEAR(look_light(&noon, &fixture->eye, NIGHT_READABLE).least, 0, 0.05f);
}

static bool noon_setup(Noon *fixture) {
    const SceneConfig config = {
        .def = scene_find("meadow"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    return scene_init(fixture, &config);
}

static void noon_teardown(Noon *fixture) {
    scene_shutdown(fixture);
}

/* long shadows belong to a low sun: they go with it, not an hour before */
TEST_F(Noon, sun_throws_shadows_until_its_last_minutes) {
    const Eye *eye = &fixture->scene.eye;
    const Vec3 no_moon = { 0, 0.6f, -0.8f };
    const float HIGH[] = { 0.10f, 0.04f, -0.006f }; /* half an hour, a quarter, just gone */
    float shaded[3];
    for (int32_t i = 0; i < 3; i++) {
        const SkyLight sky =
            sky_light_from((Vec3){ sqrtf(1 - HIGH[i] * HIGH[i]), 0, HIGH[i] }, no_moon, 0);
        shaded[i] = look_light(&sky, eye, NIGHT_DARK).shaded;
        const SkyLight closed = sky_light_under_clouds(&sky, 1);
        CHECK(look_light(&closed, eye, NIGHT_DARK).shaded < 0.05f);
    }
    CHECK(shaded[0] > 0.8f && shaded[1] > 0.8f);
    CHECK(shaded[2] < 0.05f);
}
