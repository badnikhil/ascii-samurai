/* scene deer, through its keys, and the herd in the 3D picture and on the island */
#include "check.h"

#include "deer_mesh.h"
#include "scene.h"

typedef struct {
    Scene scene;
    SolidMesh mesh;
} Field;

static bool field_setup(Field *fixture) {
    const SceneConfig config = { .def = scene_find("deer"), .sim = { .seed = 7 } };
    return scene_init(&fixture->scene, &config) &&
           mesh_init(&fixture->mesh, DEER_MESH_VERTICES, DEER_MESH_INDICES, 1);
}
static void field_teardown(Field *fixture) {
    mesh_shutdown(&fixture->mesh);
    scene_shutdown(&fixture->scene);
}
FIXTURE(Field, field_setup, field_teardown)

static void press_and_run(Field *field, int32_t key, int32_t steps) {
    Input in = input_neutral();
    in.pressed[ACT_DEBUG_SCENE_1 + key] = true;
    for (int32_t i = 0; i < steps; i++) {
        scene_step(&field->scene, &in);
        in = input_neutral();
    }
}

TEST_F(Field, she_can_stand_and_look_at_them_against_the_wind) {
    const Input rests = input_neutral();
    for (int32_t i = 0; i < 20 * SIM_HZ; i++) {
        scene_step(&fixture->scene, &rests);
    }
    CHECK(!fixture->scene.sim.deer.is_away);
}

TEST_F(Field, the_keys_do_what_the_legend_says) {
    DeerHerd *herd = &fixture->scene.sim.deer;
    press_and_run(fixture, 3, 2 * SIM_HZ);
    CHECK_INT(herd->deer[0].gait.pace, DEER_WALK);
    press_and_run(fixture, 3, 2 * SIM_HZ);
    CHECK_INT(herd->deer[0].gait.pace, DEER_TROT);
    press_and_run(fixture, 3, 2 * SIM_HZ);
    CHECK_INT(herd->deer[0].gait.pace, DEER_GALLOP);
    press_and_run(fixture, 2, SIM_HZ);
    CHECK_NEAR(herd->deer[0].walker.speed_mps, 0, 1e-3);
    press_and_run(fixture, 0, SIM_HZ);
    CHECK_INT(herd->deer[1].mood, DEER_FLEES);
    const Vec2 before = fixture->scene.sim.wind.mean_mps;
    press_and_run(fixture, 1, 1);
    CHECK_NEAR(vec2_dot(before, fixture->scene.sim.wind.mean_mps), 0, 0.5);
}

/* real sizes, and room for the largest herd */
TEST_F(Field, the_mesh_is_as_large_as_the_animal) {
    press_and_run(fixture, 2, 3 * SIM_HZ);
    const DeerHerd *herd = &fixture->scene.sim.deer;
    float tall_m[3], back_m[3];
    for (int32_t i = 0; i < 3; i++) {
        mesh_clear(&fixture->mesh);
        deer_mesh_add(&fixture->mesh, &herd->deer[i], herd->deer[i].body.pos, 1);
        tall_m[i] = back_m[i] = 0;
        float lowest_m = 1;
        for (int32_t v = 0; v < fixture->mesh.vertex_count; v++) {
            const MeshVertex *at = &fixture->mesh.vertices[v];
            tall_m[i] = fmaxf(tall_m[i], at->pos.z);
            lowest_m = fminf(lowest_m, at->pos.z);
            back_m[i] = at->stuff == COAT_TRUNK ? fmaxf(back_m[i], at->pos.z) : back_m[i];
        }
        CHECK_NEAR(lowest_m, 0, 0.03);
        CHECK_NEAR(back_m[i], DEER_BUILD[herd->deer[i].kind].shoulder_m, 0.05);
    }
    CHECK(tall_m[DEER_STAG] > tall_m[DEER_HIND] + 0.35f); /* his antlers */
    mesh_clear(&fixture->mesh);
    for (int32_t i = 0; i < DEER_MAX; i++) {
        deer_mesh_add(&fixture->mesh, &herd->deer[1], herd->deer[1].body.pos, 1);
    }
    CHECK_INT(fixture->mesh.left_out, 0);
}

/* A letter lies where `weave` says, so that must not change when the deer runs. */
TEST_F(Field, the_letters_stay_on_their_place_in_the_coat) {
    press_and_run(fixture, 3, SIM_HZ);
    static Vec3 before[2400];
    const Deer *deer = &fixture->scene.sim.deer.deer[1];
    deer_mesh_add(&fixture->mesh, deer, deer->body.pos, 1);
    const int32_t count = fixture->mesh.vertex_count;
    REQUIRE(count <= 2400);
    for (int32_t i = 0; i < count; i++) {
        before[i] = fixture->mesh.vertices[i].weave;
    }
    press_and_run(fixture, 0, SIM_HZ / 2);
    mesh_clear(&fixture->mesh);
    deer_mesh_add(&fixture->mesh, deer, deer->body.pos, 1);
    CHECK_INT(fixture->mesh.vertex_count, count);
    for (int32_t i = 0; i < count; i++) {
        CHECK_NEAR(vec3_len(vec3_sub(fixture->mesh.vertices[i].weave, before[i])), 0, 1e-6);
    }
}

TEST(on_the_island_they_live_between_the_wood_and_the_meadow) {
    static Scene island;
    const SceneConfig config = { .def = scene_find("island"), .sim = { .seed = 7 } };
    REQUIRE(scene_init(&island, &config));
    const DeerHerd *herd = &island.sim.deer;
    CHECK_INT(herd->count, DEER_HERD);
    CHECK(!village_covers(&island.sim.village, herd->home_m, 10));
    const Vec2 home = herd->home_m;
    CHECK_INT(biomes_at(&island.sim.biomes, home.x, home.y), BIOME_MEADOW);
    CHECK(hypotf(home.x - ISLAND_HOME_X_M, home.y - ISLAND_HOME_Y_M) > 44);
    float to_wood_m = 99;
    for (int32_t y = -20; y <= 20; y++) {
        for (int32_t x = -20; x <= 20; x++) {
            if (biomes_at(&island.sim.biomes, home.x + (float)x, home.y + (float)y) ==
                BIOME_FOREST) {
                to_wood_m = fminf(to_wood_m, hypotf((float)x, (float)y));
            }
        }
    }
    CHECK(to_wood_m < 17);
    CHECK(herd->has_water);
    scene_shutdown(&island);
}

TEST(on_the_island_they_drink_at_dawn) {
    static Scene island;
    const SceneConfig config = { .def = scene_find("island"), .sim = { .seed = 7 } };
    REQUIRE(scene_init(&island, &config));
    Sim *sim = &island.sim;
    const DeerHerd *herd = &sim->deer;
    bool drank[DEER_MAX] = { false };
    for (int32_t i = 0; i < 200 * SIM_HZ; i++) {
        deer_step(&sim->deer, &sim->bodies,
                  &(DeerSurroundings){ .land = sim_land(sim),
                                       .colliders = &sim->colliders,
                                       .wind = &sim->wind,
                                       .daylight = 1,
                                       .hour = 5,
                                       .sun_up = 0,
                                       .dt_s = SIM_DT_S });
        for (int32_t k = 0; k < herd->count; k++) {
            const Vec3 nose = herd->deer[k].gait.pose.at[DEER_NOSE];
            const float ground_m = terrain_height(&sim->terrain, nose.x, nose.y);
            drank[k] = drank[k] || (ground_m < herd->water_m && nose.z < herd->water_m + 0.08f);
        }
    }
    int32_t count = 0;
    for (int32_t k = 0; k < herd->count; k++) {
        count += drank[k];
    }
    CHECK(count >= 4);
    scene_shutdown(&island);
}
