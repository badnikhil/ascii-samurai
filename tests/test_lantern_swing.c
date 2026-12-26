/* A lantern in the wind is a pendulum: it is late, swings past, comes back and dies away. */
#include "check.h"

#include <math.h>

#include "clock.h"
#include "lantern_swing.h"

#define CORD_M 0.47f

static float most_in(LanternSwing *swing, Vec2 air_mps, float seconds) {
    float most = 0;
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ); i++) {
        lantern_swing_step(swing, air_mps, CORD_M);
        most = fmaxf(most, vec2_len(swing->lean));
    }
    return most;
}

TEST(lantern_hangs_still_in_a_calm) {
    LanternSwing swing = lantern_swing_held((Vec2){ 0, 0 });
    CHECK_NEAR(most_in(&swing, (Vec2){ 0, 0 }, 10), 0, 1e-9f);
}

/* 0.5 rho CdA v^2 = 0.5 * 1.2 * 0.121 * 16 = 1.16 N against 14.2 N: 0.081 rad */
TEST(steady_wind_holds_it_aside_by_drag_against_weight) {
    LanternSwing swing = { 0 };
    most_in(&swing, (Vec2){ 0, 4 }, 60);
    CHECK_NEAR(swing.lean.y, 0.081f, 0.003f);
    CHECK_NEAR(swing.lean.x, 0, 1e-6f);
    CHECK_NEAR(lantern_swing_held((Vec2){ 0, 4 }).lean.y, swing.lean.y, 0.001f);
}

/* a quarter of 1.5 s until it is where the gust would hold it; then it swings past */
TEST(gust_arrives_late_and_swings_it_past_its_place) {
    const Vec2 gust = { 6, 0 };
    const float held = lantern_swing_held(gust).lean.x;
    LanternSwing swing = { 0 };
    CHECK(most_in(&swing, gust, 0.1f) < 0.15f * held);
    CHECK(most_in(&swing, gust, 1) > 1.3f * held);
}

TEST(swing_dies_away_after_a_gust) {
    const Vec2 calm = { 0, 0 };
    LanternSwing swing = { 0 };
    most_in(&swing, (Vec2){ 8, 0 }, 0.8f);
    int32_t turns = 0;
    float last = swing.lean.x;
    const float first = most_in(&swing, calm, 1.5f);
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        lantern_swing_step(&swing, calm, CORD_M);
        turns += swing.lean.x * last < 0;
        last = swing.lean.x;
    }
    CHECK(first > 0.10f);
    CHECK(turns >= 4 && turns <= 7); /* through the middle twice in 1.5 s */
    const float later = most_in(&swing, calm, 1.5f);
    CHECK(later < 0.6f * first && later > 0.1f * first);
    most_in(&swing, calm, 5); /* 8 swings of 1.5 s in all */
    CHECK(most_in(&swing, calm, 1.5f) < 0.06f * first);
}

/* 38 degrees: there its ring meets the eaves */
TEST(storm_never_lifts_it_into_the_eaves) {
    LanternSwing swing = { 0 };
    CHECK_NEAR(most_in(&swing, (Vec2){ 25, 10 }, 5), 0.67f, 0.01f);
    CHECK(most_in(&swing, (Vec2){ 0, 0 }, 0.4f) <= 0.671f);
    CHECK(vec2_len(swing.lean) < 0.5f); /* and it comes back */
    CHECK(vec2_len(lantern_swing_held((Vec2){ 40, 0 }).lean) < 0.68f);
}

TEST(lantern_keeps_its_shape_when_it_leans) {
    const Vec2 lean = { 0.3f, -0.4f };
    const Vec3 a = { 0.16f, 0.05f, -0.3f }, b = { -0.1f, 0.12f, -0.7f };
    const Vec3 to_a = lantern_swing_turned(lean, a), to_b = lantern_swing_turned(lean, b);
    CHECK_NEAR(vec3_len(to_a), vec3_len(a), 1e-5f);
    CHECK_NEAR(vec3_len(vec3_sub(to_a, to_b)), vec3_len(vec3_sub(a, b)), 1e-5f);
    const Vec3 middle = lantern_swing_turned(lean, (Vec3){ 0, 0, -1 });
    CHECK_NEAR(middle.x, 0.6f * sinf(0.5f), 1e-5f);
    CHECK_NEAR(middle.y, -0.8f * sinf(0.5f), 1e-5f);
    CHECK_NEAR(middle.z, -cosf(0.5f), 1e-5f);
}
