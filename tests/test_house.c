#include "check.h"

#include "house.h"
#include "house_sounds.h"
#include "lane_house.h"
#include "lane_set.h"
#include "scene.h"

static bool house_open(Scene *scene) {
    const SceneConfig config = {
        .def = scene_find("house"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    return scene_init(scene, &config);
}

static Vec3 her_place(const Scene *scene) {
    return vec3_sub(scene->sim.world.ents[scene->sim.hero_entity].pos,
                    (Vec3){ 64, 64, 0 });
}

static void play_to(Scene *scene, float at_s) {
    while (sim_time_s(&scene->sim) < (double)at_s) {
        Input in;
        scene_script(scene, &in);
        scene_step(scene, &in);
    }
}

/* 7 kg let go at 1 m/s on wood that takes 0.24 of its weight runs v^2 / (2 mu g) = 0.21 m */
TEST(door_runs_on_by_its_weight_and_knocks_against_its_post) {
    Colliders colliders;
    REQUIRE(colliders_init(&colliders, 16));
    const HousePlan plan = {
        .door = { 5, 5, 0 }, .door_m = { 0.8f, 1.8f }, .runs_m = 0.77f, .room = { 0, 5, 9, 9 }
    };
    const HouseGuest nobody = { .at = { 5, 1, 0 }, .radius_m = 0.22f };
    Dwelling house;
    house_build(&house, &plan, &colliders);
    house.door_mps = 1;
    for (int32_t i = 0; i < 60; i++) {
        (void)house_step(&house, &nobody, &colliders, 1.0f / 60);
    }
    CHECK_NEAR(house.open_m, 0.212f, 0.012f);
    CHECK_NEAR(colliders_get(&colliders, house.door)->shape.at.x, 5 - house.open_m, 1e-5f);
    house.door_mps = 3;
    float knock_mps = 0;
    for (int32_t i = 0; i < 90; i++) {
        (void)house_step(&house, &nobody, &colliders, 1.0f / 60);
        knock_mps = fmaxf(knock_mps, house.knock_mps);
    }
    CHECK(knock_mps > 1 && house.open_m <= plan.runs_m && house.door_mps == 0);
    /* and shut it stops at her who stands in the way */
    const HouseGuest in_way = { .at = { 5, 5, 0 }, .radius_m = 0.22f };
    house.door_mps = -2;
    for (int32_t i = 0; i < 90; i++) {
        (void)house_step(&house, &in_way, &colliders, 1.0f / 60);
    }
    CHECK_NEAR(house.open_m, 5.4f - (5 - 0.22f), 0.05f);
    colliders_shutdown(&colliders);
}

/* the scene's own script: up to the door, in, down by the fire, up, out, and shut behind her */
TEST(she_goes_in_sits_by_the_fire_and_shuts_the_door_behind_her) {
    Scene scene;
    REQUIRE(house_open(&scene));
    const Sim *sim = &scene.sim;
    play_to(&scene, 2.1f);
    CHECK(her_place(&scene).y < LANE_HOUSE_SOUTH_M - 0.2f); /* the shut door is solid */
    CHECK_NEAR(house_open_share(&sim->house), 0, 1e-6f);
    play_to(&scene, 5.5f);
    CHECK(house_open_share(&sim->house) > 0.9f);
    play_to(&scene, 8.4f);
    CHECK(sim->house.within == 1 && sim->house.low > 0);
    CHECK_NEAR(her_place(&scene).z, LANE_FLOOR_M, 1e-3f);
    play_to(&scene, 14);
    CHECK(sim->sit.sits && hero_seiza_is_settled(&sim->seiza));
    CHECK(sim->house.low == 0); /* the paper stands before her, with her shadow on it */
    CHECK_NEAR(sim->gait.body.joint[JOINT_PELVIS].z, LANE_FLOOR_M + 0.245f, 0.01f);
    play_to(&scene, 20.0f);
    CHECK(!sim->sit.sits && !sim->seiza.is_on);
    CHECK_NEAR(sim->gait.body.joint[JOINT_PELVIS].z, LANE_FLOOR_M + HIP_HEIGHT_M, 0.06f);
    play_to(&scene, 27);
    CHECK(her_place(&scene).y < LANE_HOUSE_SOUTH_M);
    CHECK_NEAR(house_open_share(&sim->house), 0, 0.05f);
    scene_shutdown(&scene);
}

/* by the fire, down and up: neither the sword nor the hat moves without the hand that has it */
TEST(what_she_lays_down_moves_only_in_her_hand) {
    Scene scene;
    REQUIRE(house_open(&scene));
    const Sim *sim = &scene.sim;
    const Vec3 *joint = sim->gait.body.joint;
    float sword_off_m = 0, hat_off_m = 0;
    int32_t moved = 0;
    Vec3 hilt = { 0, 0, 0 };
    while (sim_time_s(sim) < 20.0) {
        const Vec3 was = hilt;
        play_to(&scene, (float)sim_time_s(sim) + 0.5f * SIM_DT_S);
        hilt = vec3_sub(sim->sword.sweep.base, vec3_scale(sim->sword.axes.fwd, 0.055f));
        const float down = sim->seiza.down;
        /* in her sash it goes with her hips */
        if (down > 0.12f && vec3_len(vec3_sub(hilt, was)) > 1e-3f) {
            const Vec3 fist = vec3_lerp(joint[JOINT_WRIST + SIDE_RIGHT],
                                        joint[JOINT_HAND + SIDE_RIGHT], 0.5f);
            sword_off_m = fmaxf(sword_off_m, vec3_len(vec3_sub(fist, hilt)));
            moved++;
        }
        if (sim->sit.hat_off > 0 && sim->sit.hat_off < 1) {
            const Vec3 tips = joint[JOINT_HAND + SIDE_LEFT];
            const Vec3 off = vec3_sub(tips, sim->sit.hat);
            hat_off_m = fmaxf(hat_off_m, fabsf(hypotf(off.x, off.y) - 0.235f));
        }
    }
    CHECK(moved > 60);
    CHECK_NEAR(sword_off_m, 0, 0.02f);
    CHECK_NEAR(hat_off_m, 0, 0.06f); /* its rim is between them */
    scene_shutdown(&scene);
}

TEST(rain_is_dull_inside_and_the_fire_is_dull_outside) {
    Scene scene;
    REQUIRE(house_open(&scene));
    const HearingFrom from = { &scene.sim, { 1, 0 }, NULL, NULL };
    HouseSounds sounds;
    house_sounds_init(&sounds, &scene.sim);
    SoundStep out = { 0 }, in = { 0 };
    const SoundBed rain = { .pa = { 0.01f, 0.01f }, .noise = { 1100, 6500, 9000 } };
    out.bed[SOUND_BED_RAIN_SOFT] = in.bed[SOUND_BED_RAIN_SOFT] = rain;
    house_sounds_hear(&sounds, &from, &out);
    CHECK_NEAR(out.bed[SOUND_BED_RAIN_SOFT].pa.left, 0.01f, 1e-7f);
    scene.sim.house.within = 1;
    house_sounds_hear(&sounds, &from, &in);
    CHECK(in.bed[SOUND_BED_RAIN_SOFT].pa.left < 0.003f);
    CHECK(in.bed[SOUND_BED_RAIN_SOFT].noise.high_hz < 1000);
    CHECK(in.bed[SOUND_BED_FIRE].pa.left > 3 * out.bed[SOUND_BED_FIRE].pa.left);
    scene_shutdown(&scene);
}
