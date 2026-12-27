/* She sits and stops a katana that is thrown at her: hero_sit, thrown_katana, the hakama of one who
 * sits, the ring of air. */
#include "check.h"
#include "sim.h"

#define FROM_RAD (-1.19f)
#define THROWN_MPS 22.0f
#define FLIGHT_S 0.5f
#define FLOOR_M 0.17f

typedef struct {
    Sim sim;
} Sitting;

static bool sitting_setup(Sitting *fixture);
static void sitting_teardown(Sitting *fixture);

FIXTURE(Sitting, sitting_setup, sitting_teardown)

static bool sitting_setup(Sitting *fixture) {
    const SimConfig config = { .seed = 7 };
    Sim *sim = &fixture->sim;
    if (!sim_init_with_terrain(sim, &config, 128, 128)) {
        return false;
    }
    const int32_t her = world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M);
    sim_set_hero(sim, her);
    sim_place_hero(sim, (Vec2){ 64, 64 });
    wind_set_mean(&sim->wind, (Vec2){ 0, 0 });
    const Vec3 at = { 64, 64, terrain_height(&sim->terrain, 64, 64) + FLOOR_M };
    const Shape stone = shape_post((Vec3){ 64, 64, at.z - FLOOR_M }, 0.7f, FLOOR_M);
    colliders_add(&sim->colliders, &stone, &SURFACE_STONE);
    sim_seat_hero(sim, at, 0.7f);
    return true;
}

static void sitting_teardown(Sitting *fixture) {
    sim_shutdown(&fixture->sim);
}

static void step(Sitting *fixture, int32_t count) {
    const Input none = input_neutral();
    for (int32_t i = 0; i < count; i++) {
        sim_step(&fixture->sim, &none);
    }
}

static float bone_m(const Skeleton *body, Joint a, Joint b, int32_t side) {
    return vec3_len(vec3_sub(body->joint[joint_of(a, side)], body->joint[joint_of(b, side)]));
}

/* how far the middle line of the blade passes from the place between the two fingers */
static float miss_m(const Sim *sim) {
    const SitHand *hand = &sim->sit.hand[SIDE_RIGHT];
    const Vec3 wrist = sim->gait.body.joint[joint_of(JOINT_WRIST, SIDE_RIGHT)];
    const Vec3 nip = vec3_add(wrist, body_axes_vector(&hand->axes, (Vec3){ 0.138f, -0.0181f, 0 }));
    const KatanaPose *pose = &sim->thrown.pose;
    const Vec3 off = vec3_sub(nip, pose->guard);
    const float along_m = vec3_dot(off, pose->axes.fwd);
    const Vec3 on = vec3_add(
        pose->guard, body_axes_vector(&pose->axes, (Vec3){ along_m, 0, katana_curve_m(along_m) }));
    return vec3_len(vec3_sub(nip, on));
}

TEST_F(Sitting, she_keeps_her_bones_while_she_sits_and_catches) {
    sim_throw_katana(&fixture->sim, FROM_RAD, THROWN_MPS, FLIGHT_S);
    for (int32_t i = 0; i < 90; i++) {
        step(fixture, 1);
        const Skeleton *body = &fixture->sim.gait.body;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            CHECK_NEAR(bone_m(body, JOINT_HIP, JOINT_KNEE, side), THIGH_M, 1e-3f);
            CHECK_NEAR(bone_m(body, JOINT_KNEE, JOINT_ANKLE, side), SHANK_M, 1e-3f);
            CHECK_NEAR(bone_m(body, JOINT_SHOULDER, JOINT_ELBOW, side), UPPER_ARM_M, 1e-3f);
            CHECK_NEAR(bone_m(body, JOINT_ELBOW, JOINT_WRIST, side), FOREARM_M, 1e-3f);
        }
    }
}

TEST_F(Sitting, katana_flies_free_and_arrives_when_and_as_it_should) {
    Sim *sim = &fixture->sim;
    const KatanaThrow how = hero_sit_throw_at(&sim->sit, FROM_RAD, THROWN_MPS, FLIGHT_S);
    ThrownKatana katana;
    katana_throw(&katana, &how);
    const float from_z = katana.balance.z, up_mps = katana.vel_mps.z;
    for (int32_t i = 0; i < 30; i++) {
        katana_step(&katana, FLIGHT_S / 30);
    }
    CHECK_NEAR(katana.balance.z, from_z + up_mps * FLIGHT_S - 0.5f * 9.80665f * FLIGHT_S * FLIGHT_S,
               2e-3f);
    CHECK_NEAR(vec3_len(vec3_sub(katana_tip(&katana.pose), katana_tip(&how.hits))), 0, 3e-3f);
    CHECK_NEAR(vec3_dot(katana.pose.axes.fwd, how.hits.axes.fwd), 1, 1e-4f);
}

TEST_F(Sitting, blade_lies_between_her_fingers_from_the_catch_on) {
    Sim *sim = &fixture->sim;
    sim_throw_katana(sim, FROM_RAD, THROWN_MPS, FLIGHT_S);
    step(fixture, 25);
    CHECK(sim->sit.held_s < 0);
    CHECK(sim->sit.reach_s > 0); /* her hand is on its way before it comes */
    step(fixture, 7);
    CHECK(sim->sit.held_s > 0);
    CHECK_INT(sim->thrown.state, KATANA_HELD);
    for (int32_t i = 0; i < 120; i++) {
        step(fixture, 1);
        CHECK_NEAR(miss_m(sim), 0, 2e-3f);
    }
    const Vec3 face = sim->gait.body.joint[JOINT_HEAD];
    const float left_m = vec3_len(vec3_sub(katana_tip(&sim->thrown.pose), face));
    CHECK(left_m > 0.27f && left_m < 0.36f); /* a finger's breadth before the brim of a hat */
}

TEST_F(Sitting, blade_does_not_jump_as_it_is_caught) {
    Sim *sim = &fixture->sim;
    sim_throw_katana(sim, FROM_RAD, THROWN_MPS, FLIGHT_S);
    for (int32_t i = 0; i < 90; i++) {
        const Vec3 before = sim->thrown.pose.guard;
        step(fixture, 1);
        CHECK(vec3_len(vec3_sub(sim->thrown.pose.guard, before)) < 1.05f * THROWN_MPS * SIM_DT_S);
    }
}

TEST_F(Sitting, hakama_lies_over_her_legs_and_on_the_floor) {
    const Sim *sim = &fixture->sim;
    step(fixture, 180);
    const ClothPiece *hakama = &sim->outfit.cloth.pieces[OUTFIT_HAKAMA];
    for (int32_t i = 0; i < hakama->cols * hakama->rows; i++) {
        const Vec3 at = hero_cloth_at(&sim->outfit, hakama->first + i, 1);
        CHECK(at.z > sim->sit.at.z - 1e-3f);
        for (int32_t side = 0; side < SIDE_COUNT && i >= hakama->cols; side++) {
            const Vec3 hip = sim->gait.body.joint[joint_of(JOINT_HIP, side)];
            const Vec3 knee = sim->gait.body.joint[joint_of(JOINT_KNEE, side)];
            const Vec3 bone = vec3_sub(knee, hip);
            const float t = clampf(vec3_dot(vec3_sub(at, hip), bone) / vec3_dot(bone, bone), 0, 1);
            CHECK(vec3_len(vec3_sub(at, vec3_lerp(hip, knee, t))) > lerpf(0.090f, 0.050f, t));
        }
    }
}

TEST_F(Sitting, keys_do_not_move_her_who_sits) {
    Input in = input_neutral();
    in.move = (Vec2){ 1, 0 };
    in.pressed[ACT_JUMP] = true;
    for (int32_t i = 0; i < 60; i++) {
        sim_step(&fixture->sim, &in);
    }
    const Vec3 at = fixture->sim.world.ents[fixture->sim.hero_entity].pos;
    CHECK_NEAR(at.x, 64, 1e-3f);
    CHECK_NEAR(at.z, fixture->sim.sit.at.z, 1e-3f);
}

TEST(ring_of_air_runs_out_and_dies_away) {
    const Shock early = { true, { 0, 0, 1 }, { 1, 0 }, 0.05f, 1, { 0, 0 } },
                late = { true, { 0, 0, 1 }, { 1, 0 }, 0.40f, 1, { 0, 0 } };
    CHECK(vec2_len(shock_wind(&early, (Vec2){ 0.6f, 0 })) > 6);
    CHECK(vec2_len(shock_wind(&early, (Vec2){ 5, 0 })) < 0.01f);
    CHECK(shock_wind(&late, (Vec2){ 0, 5.2f }).y > 2); /* out from the middle */
    CHECK(vec2_len(shock_wind(&late, (Vec2){ 0, 5.2f })) <
          vec2_len(shock_wind(&early, (Vec2){ 0.6f, 0 })));
}
