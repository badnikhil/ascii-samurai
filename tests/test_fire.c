#include "check.h"
#include "fire.h"

#define STEP_S (1.0f / 60)

static void burn(Fires *fires, float rain_mm_h, float for_s) {
    for (float t = 0; t < for_s; t += STEP_S) {
        fires_step(fires, rain_mm_h, STEP_S);
    }
}

TEST(rain_brings_a_fire_down_and_a_log_lets_it_flare) {
    Fires fires = { 0 };
    Fire *fire = fires_add(&fires, (Vec3){ 0, 0, 0 }, 0.4f);
    REQUIRE(fire);
    burn(&fires, 0, 5);
    const float dry = fire->burns;
    CHECK(dry > 0.9f);
    burn(&fires, 20, 30);
    CHECK(fire->burns < 0.35f * dry);
    CHECK(fire->burns > 0); /* the coals live */
    burn(&fires, 0, 90);
    CHECK(fire->burns > 0.8f * dry);
    const float before = fire->burns;
    fire_feed(fire);
    burn(&fires, 0, 5);
    CHECK(fire->burns > before);
    burn(&fires, 0, 7200);
    CHECK(fire->burns < 0.05f); /* no wood is left */
}

TEST(a_fire_for_the_night_is_out_by_day) {
    Fires fires = { 0 };
    Fire *fire = fires_add(&fires, (Vec3){ 0, 0, 0 }, 0.4f);
    REQUIRE(fire);
    fire->is_kept = fire->is_for_night = true;
    fires_tend(&fires, 0.9f, true);
    burn(&fires, 0, 5);
    CHECK(fire->burns <= 0);
    fires_tend(&fires, -0.1f, false);
    burn(&fires, 0, 10);
    CHECK(fire->burns > 0.9f);
}
