/* She sharpens her sword: whetstone, whet_pose, blade_edge, and what a dull edge costs a cut. */
#include "check.h"
#include "scene.h"

typedef struct {
    Scene scene;
    Input in;
} Work;

static bool work_setup(Work *fixture);
static void work_teardown(Work *fixture);

FIXTURE(Work, work_setup, work_teardown)

static void step(Work *fixture, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        scene_step(&fixture->scene, &fixture->in);
        memset(fixture->in.pressed, 0, sizeof fixture->in.pressed);
    }
}

static void press(Work *fixture, Action action, int32_t then_steps) {
    fixture->in.pressed[action] = true;
    step(fixture, then_steps);
}

/* she kneels, the stone is wet and the blade on it */
static bool work_setup(Work *fixture) {
    const SceneConfig config = { .def = scene_find("whetstone"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_TOPDOWN,
                                 .cells_per_metre = 4 };
    fixture->in = input_neutral();
    return scene_init(&fixture->scene, &config);
}

static void work_teardown(Work *fixture) {
    scene_shutdown(&fixture->scene);
}

/* to the ends of the stone and back, `count` ways */
static void stroke(Work *fixture, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        fixture->in.move.y = fixture->scene.sim.whetstone.along < 0 ? -1.0f : 1.0f;
        step(fixture, 90);
    }
    fixture->in.move.y = 0;
}

static void begin_work(Work *fixture, bool wets) {
    step(fixture, 180);
    press(fixture, ACT_INTERACT, 220);
    if (wets) {
        press(fixture, ACT_INTERACT, 240);
    }
    fixture->in.move.y = -1;
    step(fixture, 1);
    fixture->in.move.y = 0;
    step(fixture, 200);
}

TEST_F(Work, a_side_is_ground_only_by_strokes_on_it) {
    begin_work(fixture, true);
    const Sim *sim = &fixture->scene.sim;
    CHECK_INT(sim->whetstone.doing, WHET_GRINDS);
    const BladeEdge before = sim->edge;
    step(fixture, 120);
    CHECK_NEAR(sim->edge.worn[0], before.worn[0], 0); /* nothing goes on by itself */
    stroke(fixture, 6);
    CHECK_INT(sim->whetstone.strokes, 6);
    CHECK(sim->edge.worn[0] < 0.6f * before.worn[0]);
    CHECK_NEAR(sim->edge.worn[1], before.worn[1], 0);
    CHECK_NEAR(blade_edge_blunt(&sim->edge), blade_edge_blunt(&before), 0); /* a burr */
    press(fixture, ACT_ATTACK, 90);
    stroke(fixture, 6);
    CHECK(blade_edge_blunt(&sim->edge) < 0.7f * blade_edge_blunt(&before));
}

TEST_F(Work, dry_or_steep_or_in_a_hurry_it_scratches) {
    begin_work(fixture, true);
    Sim *sim = &fixture->scene.sim;
    const float before = sim->edge.worn[0];
    sim->whetstone.tilt_rad = 0.5f;
    stroke(fixture, 2);
    CHECK(sim->edge.worn[0] > before);
    sim->whetstone.tilt_rad = WHET_GOOD_RAD;
    const float half = sim->edge.worn[0] = 0.5f;
    fixture->in.held[ACT_RUN] = true;
    stroke(fixture, 2);
    CHECK(sim->edge.worn[0] > half);
    fixture->in.held[ACT_RUN] = false;
    sim->whetstone.wet = 0;
    const float hurried = sim->edge.worn[0];
    stroke(fixture, 2);
    CHECK(sim->edge.worn[0] > hurried);
}

/* bones keep their length, her fist the hilt, and the edge the stone, whatever keys come */
TEST_F(Work, steel_stays_on_the_stone_and_hands_on_the_steel) {
    begin_work(fixture, true);
    const Sim *sim = &fixture->scene.sim;
    const Skeleton *body = &sim->gait.body;
    float most_short_m = 0;
    for (int32_t i = 0; i < 900; i++) {
        fixture->in.move.y = i % 170 < 85 ? -1.0f : 1.0f;
        fixture->in.pressed[ACT_ATTACK] = i == 400;
        step(fixture, 1);
        most_short_m = fmaxf(most_short_m, sim->whet_pose.short_m);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            CHECK_NEAR(vec3_len(vec3_sub(body->joint[JOINT_HIP + side],
                                         body->joint[JOINT_KNEE + side])), THIGH_M, 1e-3f);
            CHECK_NEAR(vec3_len(vec3_sub(body->joint[JOINT_ELBOW + side],
                                         body->joint[JOINT_WRIST + side])), FOREARM_M, 1e-3f);
        }
        if (sim->whetstone.doing != WHET_GRINDS || sim->whetstone.doing_s < 0.6f) {
            continue;
        }
        const float on_m = whet_pose_contact_m(&sim->whetstone);
        const BodyAxes *axes = &sim->sword.axes;
        const float edge_m = katana_curve_m(on_m) + 0.5f * lerpf(0.031f, 0.021f, on_m / BLADE_M);
        const Vec3 off = body_axes_vector(axes, (Vec3){ on_m, 0, edge_m });
        const Vec3 on = vec3_add(sim->sword.sweep.base, off);
        CHECK_NEAR(on.z - sim->whetstone.at.z, WHET_STONE_TOP_M, 1e-3f);
    }
    CHECK(most_short_m < 0.01f);
}

TEST_F(Work, she_gets_up_with_her_sword_in_its_sheath) {
    begin_work(fixture, true);
    stroke(fixture, 1);
    press(fixture, ACT_SIT, 700);
    const Sim *sim = &fixture->scene.sim;
    CHECK(!whetstone_runs(&sim->whetstone));
    CHECK_INT(sim->sword.move, MOVE_SHEATHED);
    CHECK(sim->gait.body.joint[JOINT_PELVIS].z - sim->whetstone.at.z > 0.7f);
}

/* a blow against the thick post of scene slash with a keen edge and with a blunt one */
static float cut_deep_j(float blunt) {
    BladeCut cut = { .energy_j = 100, .blunt = blunt };
    return cut_claim(&cut, 60);
}

TEST(a_blunt_edge_gets_less_far_for_the_same_blow) {
    CHECK_NEAR(cut_deep_j(0), 60, 0);
    CHECK_NEAR(cut_deep_j(1), 50, 1e-4f);
    const BladeEdge keen = { { 0, 0 } }, blunt = { { 1, 1 } };
    CHECK_NEAR(blade_edge_blunt(&keen), 0, 0);
    CHECK(blade_edge_blunt(&blunt) > 1);
    CHECK_NEAR(blade_edge_shine(&keen), 1, 0);
}
