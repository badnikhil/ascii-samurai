#include "check.h"

#include "lane_garden.h"
#include "lane_set.h"
#include "scene.h"

static int32_t solids_at(const Scene *scene, Vec2 off_m, float radius_m) {
    const Vec2 middle = LANE_AT_M;
    ColliderId found[4];
    return colliders_query_circle(&scene->sim.colliders, vec2_add(middle, off_m), radius_m, found,
                                  4);
}

/* From outside the gate over every stepping stone she meets nothing; what looks solid is. */
TEST(lane_garden_leaves_the_way_open_and_stands_firm) {
    Scene scene;
    const SceneConfig config = {
        .def = scene_find("lane"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    REQUIRE(scene_init(&scene, &config));
    Vec2 from = { LANE_GATE_POSTS.x - 1.5f, 0.5f * (LANE_GATE_POSTS.y + LANE_GATE_POSTS.w) };
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        const Vec2 to = { LANE_STONES[i].x, LANE_STONES[i].y };
        for (int32_t step = 0; step <= 10; step++) {
            const Vec2 at = vec2_add(from, vec2_scale(vec2_sub(to, from), 0.1f * (float)step));
            CHECK_INT(solids_at(&scene, at, 0.25f), 0);
        }
        from = to;
    }
    for (int32_t i = 0; i < LANE_FENCES; i++) {
        const Vec4 line = LANE_FENCE_LINES[i];
        const Vec2 middle = { 0.5f * (line.x + line.z), 0.5f * (line.y + line.w) };
        CHECK(solids_at(&scene, middle, 0.02f) > 0);
    }
    for (int32_t i = 0; i < LANE_ROCKS; i++) {
        CHECK(solids_at(&scene, (Vec2){ LANE_ROCKS_M[i].x, LANE_ROCKS_M[i].y }, 0.02f) > 0);
    }
    for (int32_t i = 0; i < LANE_SHRUBS; i++) {
        CHECK(solids_at(&scene, (Vec2){ LANE_SHRUBS_M[i].x, LANE_SHRUBS_M[i].y }, 0.02f) > 0);
    }
    scene_shutdown(&scene);
}
