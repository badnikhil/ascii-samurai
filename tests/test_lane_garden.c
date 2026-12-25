#include "check.h"

#include "footing.h"
#include "lane_garden.h"
#include "lane_house.h"
#include "lane_set.h"
#include "look_scene.h"
#include "scene.h"

static int32_t solids_at(const Scene *scene, Vec2 off_m, float radius_m) {
    const Vec2 middle = LANE_AT_M;
    ColliderId found[4];
    return colliders_query_circle(&scene->sim.colliders, vec2_add(middle, off_m), radius_m, found,
                                  4);
}

/* what she could not step over there */
static bool is_barred(const Scene *scene, Vec2 off_m) {
    const Vec2 at = vec2_add((Vec2)LANE_AT_M, off_m);
    const Colliders *solids = &scene->sim.colliders;
    ColliderId found[4];
    const int32_t count = colliders_query_circle(solids, at, 0.25f, found, 4);
    bool barred = false;
    for (int32_t i = 0; i < count; i++) {
        const float ground_m = terrain_height(&scene->sim.terrain, at.x, at.y);
        barred = barred || colliders_get(solids, found[i])->shape.z1 > ground_m + 0.1f;
    }
    return barred;
}

static bool lane_open(Scene *scene) {
    const SceneConfig config = {
        .def = scene_find("lane"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    return scene_init(scene, &config);
}

/* how high she is over the earth after so many steps */
static float height_after(Sim *sim, const Input *in, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        sim_step(sim, in);
    }
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    return at.z - terrain_height(&sim->terrain, at.x, at.y);
}

static FootingKind footing_under_her(const Scene *scene) {
    const Sim *sim = &scene->sim;
    return footing_of_hero(sim, scene->def->paved_at, sim->world.ents[sim->hero_entity].pos).kind;
}

/* From outside the gate over every stepping stone nothing bars her; what looks solid is. */
TEST(lane_garden_leaves_the_way_open_and_stands_firm) {
    Scene scene;
    REQUIRE(lane_open(&scene));
    Vec2 from = { LANE_GATE_POSTS.x - 1.5f, 0.5f * (LANE_GATE_POSTS.y + LANE_GATE_POSTS.w) };
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        const Vec2 to = { LANE_STONES[i].x, LANE_STONES[i].y };
        for (int32_t step = 0; step <= 10; step++) {
            const Vec2 at = vec2_add(from, vec2_scale(vec2_sub(to, from), 0.1f * (float)step));
            CHECK(!is_barred(&scene, at));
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

TEST(she_steps_onto_the_stones_at_the_pond_and_the_one_at_the_door) {
    Scene scene;
    REQUIRE(lane_open(&scene));
    Sim *sim = &scene.sim;
    const Vec2 middle = LANE_AT_M;
    const Input still = input_neutral();
    ShoreStone stones[LANE_SHORE_MAX];
    const int32_t count = lane_shore(stones);
    CHECK(count > 10 && count < LANE_SHORE_MAX);
    for (int32_t i = 0; i < count; i++) {
        const Vec3 foot = stones[i].foot;
        sim_place_hero(sim, vec2_add(middle, (Vec2){ foot.x, foot.y }));
        const float up_m = height_after(sim, &still, 60);
        CHECK(up_m > foot.z + stones[i].size.z - 1e-3f && up_m < 0.12f); /* a neighbour is higher */
        CHECK_INT(footing_under_her(&scene), FOOTING_STONE);            /* in the water too */
    }
    const Vec2 before = { middle.x + 0.5f * (LANE_STEP_M.x + LANE_STEP_M.z),
                          middle.y + LANE_STEP_M.y - 0.6f };
    Input north = input_neutral();
    north.move = (Vec2){ 0, 1 };
    sim_place_hero(sim, before);
    float on_stone_m = 0; /* over it onto the veranda, as far as the doors */
    for (int32_t i = 0; i < 240; i++) {
        const float up_m = height_after(sim, &north, 1);
        on_stone_m = fabsf(up_m - LANE_STEP_UP_M) < 1e-3f ? up_m : on_stone_m;
    }
    CHECK_NEAR(on_stone_m, LANE_STEP_UP_M, 1e-3f);
    CHECK_NEAR(height_after(sim, &north, 1), LANE_FLOOR_M, 1e-3f);
    CHECK_INT(footing_under_her(&scene), FOOTING_WOOD);
    scene_shutdown(&scene);
}

/* up without the stone, along it past the posts at a walk and a run, and down again */
TEST(veranda_of_the_lane_carries_her) {
    Scene scene;
    REQUIRE(lane_open(&scene));
    Sim *sim = &scene.sim;
    const Vec2 middle = LANE_AT_M;
    Input go = input_neutral();
    sim_place_hero(sim, (Vec2){ middle.x + LANE_HOUSE_EAST_M - 0.8f,
                                middle.y + LANE_HOUSE_SOUTH_M - LANE_DECK_M - 0.8f });
    go.move = (Vec2){ 0, 1 };
    CHECK_NEAR(height_after(sim, &go, 240), LANE_FLOOR_M, 1e-3f);
    const Entity *she = &sim->world.ents[sim->hero_entity];
    const float from_x = she->pos.x;
    go.move = (Vec2){ -1, 0 };
    for (int32_t i = 0; i < 180; i++) {
        go.held[ACT_RUN] = i > 90;
        CHECK_NEAR(height_after(sim, &go, 1), LANE_FLOOR_M, 1e-3f);
    }
    CHECK(from_x - she->pos.x > 3); /* no post bars her */
    go = input_neutral();
    go.move = (Vec2){ 0, -1 };
    CHECK(height_after(sim, &go, 120) < 0.15f); /* the ground, or a flat stone */
    scene_shutdown(&scene);
}

/* dropped from 1 m: 0.83 of its speed is left, so 0.69 of its height; of the earth 0.09 */
TEST(stone_springs_back_from_the_step_stone) {
    Scene scene;
    REQUIRE(lane_open(&scene));
    Sim *sim = &scene.sim;
    const Vec2 at = vec2_add((Vec2)LANE_AT_M, (Vec2){ 0.5f * (LANE_STEP_M.x + LANE_STEP_M.z),
                                                      0.5f * (LANE_STEP_M.y + LANE_STEP_M.w) });
    const float top_m = terrain_height(&sim->terrain, at.x, at.y) + LANE_STEP_UP_M + STONE_RADIUS_M;
    REQUIRE(stones_add(&sim->stones, &sim->bodies, (Vec3){ at.x, at.y, top_m + 1 }, (Vec3){ 0 }));
    const Input still = input_neutral();
    float highest_m = 0;
    bool is_back = false;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        sim_step(sim, &still);
        is_back = is_back || sim->bodies.vel_z[sim->stones.ids[0]] > 0;
        const float up_m = sim->bodies.pos_z[sim->stones.ids[0]] - top_m;
        highest_m = is_back ? fmaxf(highest_m, up_m) : 0;
    }
    CHECK_NEAR(highest_m, 0.69f, 0.03f);
    scene_shutdown(&scene);
}

/* the height of her lower ankle in the picture, over the earth */
static float ankle_shown(const Scene *scene, LookScene *look) {
    const LookFrom from = { &scene->sim, &scene->orbit, &scene->eye,      NIGHT_DARK,
                            1,           1.78f,         scene->def->dress };
    look_scene_collect(look, &from);
    const Vec3 her = look->her;
    const float low_m = fminf(look->spheres[0].z, look->spheres[2].z); /* ankle, knee, ankle */
    return low_m + look->origin.z - terrain_height(&scene->sim.terrain, her.x, her.y);
}

TEST(her_feet_are_shown_on_the_flat_stones_not_in_them) {
    Scene scene;
    LookScene look;
    REQUIRE(lane_open(&scene));
    REQUIRE(look_scene_init(&look));
    const Vec2 middle = LANE_AT_M;
    const Input still = input_neutral();
    const Vec2 earth = { -4.7f, -2.2f };
    sim_place_hero(&scene.sim, vec2_add(middle, earth));
    height_after(&scene.sim, &still, 60);
    const float on_earth_m = ankle_shown(&scene, &look);
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        sim_place_hero(&scene.sim, vec2_add(middle, (Vec2){ LANE_STONES[i].x, LANE_STONES[i].y }));
        CHECK_NEAR(height_after(&scene.sim, &still, 60), LANE_FLAG_UP_M, 1e-3f);
        CHECK_NEAR(ankle_shown(&scene, &look) - on_earth_m, LANE_FLAG_UP_M, 0.005f);
    }
    look_scene_shutdown(&look);
    scene_shutdown(&scene);
}
