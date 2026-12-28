/* where the reeds of the 3D picture stand */
#include "check.h"

#include "look_reeds.h"

#define POSTS 64
#define POND_FROM 20 /* west of that dry land, then ever deeper; in the north it runs */
#define PER_M (32767 / LOOK_DEEP_M)

TEST(reeds_stand_in_the_shallows_of_still_water) {
    static float height[POSTS * POSTS];
    static LookWater water[POSTS * POSTS];
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        water[i].depth = (int16_t)(0.05f * (float)(i % POSTS - POND_FROM) * PER_M);
        water[i].flow_x = i / POSTS >= POSTS / 2 ? 16000 : 0; /* 1 m/s */
    }
    const LookLand land = {
        .cols = POSTS, .rows = POSTS, .water = water, .height = height, .made = 1
    };
    const Orbit orbit = orbit_start((Vec3){ 24, 16, 0 });
    const Terrain flat = { .height = height,
                           .posts_x = POSTS,
                           .posts_y = POSTS,
                           .last_x_m = 63,
                           .last_y_m = 63 };
    const OrbitView camera = orbit_view(&orbit, &flat, 1);
    LookReeds reeds = { 0 };
    const Boat none = { .is_there = false };
    const ReedsSeen seen = {
        &land, &camera, &none, { 0, 0, 0 }, { 24, 16, 0 }, 1.8f, 172
    };
    look_reeds_collect(&reeds, &seen);
    CHECK(reeds.count > 40 && reeds.seen_count > 0 && reeds.seen_count < reeds.count);
    for (int32_t i = 0; i < reeds.count; i++) {
        const Vec4 foot = reeds.all[i].foot;
        CHECK(foot.x > POND_FROM - 5 && foot.x < POND_FROM + 10);
        CHECK(foot.y < POSTS / 2 + 1);
    }
    CHECK_NEAR(reeds.dry, 0, 1e-6f);
    look_reeds_free(&reeds);
}
