/* scene deer, through its keys, and the herd in the 3D picture and on the island */
#include "check.h"

#include "deer_mesh.h"
#include "scene.h"

typedef struct {
    Scene scene;
} Field;

static bool field_setup(Field *fixture) {
    const SceneConfig config = { .def = scene_find("deer"), .sim = { .seed = 7 } };
    return scene_init(&fixture->scene, &config);
}
static void field_teardown(Field *fixture) {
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

/* real sizes: hooves on the ground, the back at its height, and antlers over it */
TEST_F(Field, the_pipes_are_as_large_as_the_animal) {
    press_and_run(fixture, 2, 3 * SIM_HZ);
    const DeerHerd *herd = &fixture->scene.sim.deer;
    float tall_m[3];
    for (int32_t i = 0; i < 3; i++) {
        const Deer *deer = &herd->deer[i];
        DeerPipe pipes[DEER_PIPES] = { 0 };
        deer_pipes(deer, i, deer->body.pos, 1, pipes);
        float lowest_m = 1;
        tall_m[i] = 0;
        for (int32_t k = 0; k < DEER_PIPES; k++) {
            for (int32_t p = 0; p < (int32_t)pipes[k].points[0].w; p++) {
                lowest_m = fminf(lowest_m, pipes[k].points[p].z);
                tall_m[i] = fmaxf(tall_m[i], pipes[k].points[p].z);
            }
        }
        CHECK_NEAR(lowest_m, 0, 0.03);
        /* the first pipe is the trunk, a fifth of the height deep to each side */
        CHECK_NEAR(pipes[0].points[2].z / DEER_BUILD[deer->kind].shoulder_m, 0.77, 0.06);
    }
    CHECK(tall_m[DEER_STAG] > tall_m[DEER_HIND] + 0.35f);
}

TEST(every_kind_has_its_net_and_the_coarse_one_is_a_quarter_of_it) {
    DeerForms forms = { 0 };
    REQUIRE(deer_forms_init(&forms));
    for (int32_t kind = 0; kind < DEER_KINDS; kind++) {
        CHECK(forms.fine[kind].count > 3000);
        CHECK(forms.coarse[kind].count < 0.4f * (float)forms.fine[kind].count);
    }
    for (int32_t i = 0; i < forms.mesh.index_count; i++) {
        CHECK(forms.mesh.indices[i] < (uint32_t)forms.mesh.vertex_count);
    }
    deer_forms_shutdown(&forms);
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
