/* The low cut: crouch held and attack. A level blow below the knees, for what does not grow as high
 * as her others go. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "grass_fixture.h"
#include "hero_pose.h"
#include "sim.h"
#include "sword_room.h"

#define START_E_M 64.1f
#define START_N_M 63.4f
#define IN_THE_BLOW_MPS 10.0f
/* hero_body.c, the measures of her sleeves and thighs: at the elbow and wrist, hip and knee */
static const float SLEEVE_M[2] = { 0.032f, 0.036f }, LEG_M[2] = { 0.090f, 0.050f };

typedef struct {
    Sim sim;
    Input in;
} Mower;

static bool mower_setup(Mower *fixture);
static void mower_teardown(Mower *fixture);
static void sow(Mower *f, uint8_t length_cm);
static void step(Mower *f);
static void press_attack(Mower *f, bool crouches);
static void wait_steps(Mower *f, int32_t steps);
static void on_guard(Mower *f);
static void tilt_the_ground(Mower *f, float rise, float towards_rad);
static float between_arms_and_thighs_m(const Skeleton *body);
static float knee_bend_deg(const HeroGait *gait, int32_t side);
static Vec2 from_her(GroundCell cell);

FIXTURE(Mower, mower_setup, mower_teardown)

TEST_F(Mower, blade_runs_level_between_20_and_46_cm_over_the_whole_arc) {
    on_guard(fixture);
    press_attack(fixture, true);
    const HeroSword *sword = &fixture->sim.sword;
    CHECK_INT(sword->move, MOVE_LOW_CUT);
    float lowest_m = 9, highest_m = 0, middle_m = 0, first_rad = 0, last_rad = 0, peak_mps = 0;
    int32_t steps = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
        const SwordSweep *s = &sword->sweep;
        if (!s->cutting || s->tip_mps < IN_THE_BLOW_MPS) {
            continue;
        }
        const float turn_rad = atan2f(s->tip.y - START_N_M, s->tip.x - START_E_M);
        first_rad = steps == 0 ? turn_rad : first_rad;
        last_rad = turn_rad;
        lowest_m = fminf(lowest_m, fminf(s->tip.z, s->base.z));
        highest_m = fmaxf(highest_m, fmaxf(s->tip.z, s->base.z));
        middle_m += 0.5f * (s->tip.z + s->base.z);
        peak_mps = fmaxf(peak_mps, s->tip_mps);
        steps++;
    }
    REQUIRE(steps >= 8);
    CHECK(lowest_m > 0.20f);
    CHECK(highest_m < 0.46f);
    CHECK_NEAR(middle_m / (float)steps, 0.34, 0.03);
    CHECK(first_rad < -1.0f); /* from her right to her left */
    CHECK(last_rad > 0.6f);
    CHECK(peak_mps > 15 && peak_mps < 25); /* as her other cuts */
}

/* right to left and back, also when she has come back on guard in between; any other blow ends it
 */
TEST_F(Mower, low_cuts_go_to_and_fro) {
    on_guard(fixture);
    const HeroSword *sword = &fixture->sim.sword;
    for (int32_t nth = 0; nth < 4; nth++) {
        press_attack(fixture, true);
        CHECK_INT(sword->move, nth % 2 == 0 ? MOVE_LOW_CUT : MOVE_LOW_RETURN);
        float from_rad = 0, to_rad = 0, lowest_m = 9, highest_m = 0;
        int32_t steps = 0;
        for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
            step(fixture);
            const SwordSweep *s = &sword->sweep;
            if (s->cutting && s->tip_mps > IN_THE_BLOW_MPS) {
                to_rad = atan2f(s->tip.y - START_N_M, s->tip.x - START_E_M);
                from_rad = steps++ == 0 ? to_rad : from_rad;
                lowest_m = fminf(lowest_m, fminf(s->tip.z, s->base.z));
                highest_m = fmaxf(highest_m, fmaxf(s->tip.z, s->base.z));
            }
        }
        CHECK(nth % 2 == 0 ? from_rad < -1 && to_rad > 0.6f : from_rad > 1 && to_rad < -0.6f);
        CHECK(lowest_m > 0.20f && highest_m < 0.46f);
    }
    press_attack(fixture, true);
    wait_steps(fixture, SIM_HZ);
    press_attack(fixture, false);
    wait_steps(fixture, SIM_HZ);
    press_attack(fixture, true);
    CHECK_INT(sword->move, MOVE_LOW_CUT);
}

TEST_F(Mower, she_goes_down_on_bent_knees_with_both_feet_planted_and_comes_up_again) {
    on_guard(fixture);
    fixture->in.move = (Vec2){ 1, 0 }; /* the key does not take her out of it */
    press_attack(fixture, true);
    const HeroGait *gait = &fixture->sim.gait;
    const Skeleton *body = &gait->body;
    float hips_m = 9, front_deg = 0;
    int32_t steps = 0;
    for (int32_t i = 0; i < SIM_HZ * 3 / 4; i++) {
        step(fixture);
        if (fixture->sim.sword.sweep.cutting &&
            fixture->sim.sword.sweep.tip_mps > IN_THE_BLOW_MPS) {
            CHECK(gait->foot[SIDE_LEFT].planted && gait->foot[SIDE_RIGHT].planted);
            hips_m = fminf(hips_m, body->joint[JOINT_PELVIS].z);
            front_deg = fmaxf(front_deg, knee_bend_deg(gait, SIDE_RIGHT));
            steps++;
        }
    }
    CHECK(steps >= 8);
    CHECK(hips_m < 0.58f); /* standing: 0.87 */
    CHECK(front_deg > 90); /* of a deep lunge */
    fixture->in.move = (Vec2){ 0, 0 };
    wait_steps(fixture, SIM_HZ);
    CHECK_INT(fixture->sim.sword.move, MOVE_GUARD);
    CHECK(body->joint[JOINT_PELVIS].z > 0.75f);
}

TEST_F(Mower, one_blow_takes_a_whole_arc_out_of_tall_grass) {
    sow(fixture, 90);
    on_guard(fixture);
    press_attack(fixture, true);
    wait_steps(fixture, SIM_HZ);
    const Grass *grass = &fixture->sim.grass;
    int32_t cut = 0, left_standing = 0, elsewhere = 0;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        const Vec2 at = from_her((GroundCell){ i % grass->grid->cols, i / grass->grid->cols });
        const float far_m = vec2_len(at), turn_rad = atan2f(at.y, at.x);
        const bool is_cut = grass->length_cm[i] < 90;
        const bool in_arc = far_m > 0.9f && far_m < 1.4f && turn_rad > -0.6f && turn_rad < 0.4f;
        cut += is_cut;
        left_standing += in_arc && !is_cut;
        elsewhere += is_cut && (far_m > 1.8f || at.x < 0);
        CHECK(!is_cut || (grass->length_cm[i] > 20 && grass->length_cm[i] < 60));
    }
    CHECK(cut >= 15); /* nearly a square metre */
    CHECK_INT(left_standing, 0);
    CHECK_INT(elsewhere, 0);
    CHECK(fixture->sim.clippings.made >= 75);
}

TEST_F(Mower, grass_that_is_lower_than_the_blade_is_not_cut) {
    sow(fixture, 20);
    on_guard(fixture);
    press_attack(fixture, true);
    wait_steps(fixture, SIM_HZ);
    CHECK_INT(fixture->sim.clippings.made, 0);
}

TEST_F(Mower, from_the_sheath_she_draws_and_goes_straight_into_it) {
    press_attack(fixture, true);
    CHECK_INT(fixture->sim.sword.move, MOVE_DRAW);
    bool cuts_high = false;
    for (int32_t i = 0; i < SIM_HZ && fixture->sim.sword.move != MOVE_LOW_CUT; i++) {
        step(fixture);
        cuts_high = cuts_high || fixture->sim.sword.move == MOVE_DRAW_CUT;
    }
    CHECK_INT(fixture->sim.sword.move, MOVE_LOW_CUT);
    CHECK(!cuts_high);
}

TEST_F(Mower, runner_and_one_who_stands_upright_cut_as_ever) {
    on_guard(fixture);
    press_attack(fixture, false);
    CHECK_INT(fixture->sim.sword.move, MOVE_FALLING_CUT);
    wait_steps(fixture, 2 * SIM_HZ);
    fixture->in.move = (Vec2){ 1, 0 };
    fixture->in.held[ACT_RUN] = true;
    wait_steps(fixture, 2 * SIM_HZ);
    press_attack(fixture, true);
    CHECK_INT(fixture->sim.sword.move, MOVE_RUNNING_CUT);
}

TEST_F(Mower, both_fists_stay_on_the_hilt) {
    static const float GRIP_M[SIDE_COUNT] = { [SIDE_LEFT] = 0.22f, [SIDE_RIGHT] = 0.055f };
    on_guard(fixture);
    press_attack(fixture, true);
    wait_steps(fixture, SIM_HZ / 2);
    press_attack(fixture, true); /* and straight back */
    float off_m = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
        const HeroSword *sword = &fixture->sim.sword;
        const Vec3 *joint = fixture->sim.gait.body.joint;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 palm = vec3_lerp(joint[JOINT_WRIST + side], joint[JOINT_HAND + side], 0.5f);
            const Vec3 grip =
                vec3_sub(sword->sweep.base, vec3_scale(sword->axes.fwd, GRIP_M[side]));
            off_m = fmaxf(off_m, vec3_len(vec3_sub(palm, grip)));
        }
    }
    CHECK(off_m < 0.01f);
}

/* to and fro: nowhere is more of a sleeve in her trousers than cloth gives way */
TEST_F(Mower, her_arms_keep_off_her_thighs) {
    on_guard(fixture);
    float nearest_m = 1;
    for (int32_t nth = 0; nth < 2; nth++) {
        press_attack(fixture, true);
        for (int32_t i = 0; i < SIM_HZ * 3 / 4; i++) {
            step(fixture);
            nearest_m = fminf(nearest_m, between_arms_and_thighs_m(&fixture->sim.gait.body));
        }
    }
    CHECK(nearest_m > -0.005f);
}

/* 10 and 20 degrees: up, down and across, to and fro */
TEST_F(Mower, on_a_slope_the_blade_runs_along_the_ground) {
    for (int32_t nth = 0; nth < 16; nth++) {
        if (nth % 2 == 0) {
            tilt_the_ground(fixture, nth < 8 ? 0.176f : 0.364f, (float)(nth / 2 % 4) * PI_F / 2);
            on_guard(fixture);
        }
        const HeroSword *sword = &fixture->sim.sword;
        press_attack(fixture, true);
        float lowest_m = 9, highest_m = 0;
        for (int32_t i = 0; i < SIM_HZ * 3 / 4; i++) {
            step(fixture);
            const SwordSweep *s = &sword->sweep;
            if (s->cutting && s->tip_mps > IN_THE_BLOW_MPS) {
                const Terrain *land = &fixture->sim.terrain;
                const float tip_m = s->tip.z - terrain_height(land, s->tip.x, s->tip.y);
                const float base_m = s->base.z - terrain_height(land, s->base.x, s->base.y);
                lowest_m = fminf(lowest_m, fminf(tip_m, base_m));
                highest_m = fmaxf(highest_m, fmaxf(tip_m, base_m));
            }
        }
        CHECK(lowest_m > 0.20f);
        CHECK(highest_m < 0.52f);
    }
}

/* whatever foot is in the air as the key is pressed: it comes down, and the blow comes no later */
TEST_F(Mower, who_walks_puts_her_last_foot_down_and_cuts_without_delay) {
    on_guard(fixture);
    for (int32_t nth = 0; nth < 24; nth++) {
        const float way_rad = 0.9f * (float)nth;
        fixture->in.move = (Vec2){ cosf(way_rad), sinf(way_rad) };
        wait_steps(fixture, SIM_HZ / 2 + 3 * nth);
        press_attack(fixture, true);
        int32_t first = 0, lifted = 0;
        for (int32_t i = 1; i <= SIM_HZ * 3 / 4; i++) {
            step(fixture);
            const SwordSweep *s = &fixture->sim.sword.sweep;
            if (s->cutting && s->tip_mps > IN_THE_BLOW_MPS) {
                const Foot *foot = fixture->sim.gait.foot;
                first = first == 0 ? i : first;
                lifted += !foot[SIDE_LEFT].planted || !foot[SIDE_RIGHT].planted;
            }
        }
        CHECK_INT(lifted, 0);
        CHECK(first > 0 && first <= 20 + SIM_HZ / 10); /* standing: 20 */
        wait_steps(fixture, SIM_HZ / 2);
    }
}

TEST_F(Mower, nobody_leaps_out_of_the_lunge) {
    on_guard(fixture);
    press_attack(fixture, true);
    wait_steps(fixture, SIM_HZ / 4);
    fixture->in.pressed[ACT_JUMP] = true;
    wait_steps(fixture, SIM_HZ / 6);
    CHECK_NEAR(fixture->sim.world.ents[fixture->sim.hero_entity].pos.z, 0, 0.01);
}

/* a stone block at her right, where the blade begins once she is down: a low one is no hindrance */
TEST_F(Mower, room_for_the_low_cut_is_asked_where_she_will_be_down) {
    on_guard(fixture);
    static const float HIGH_M[] = { 0.15f, 0.5f };
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < 2; i++) {
        const Shape block = shape_post((Vec3){ START_E_M, START_N_M - 0.95f, 0 }, 0.35f, HIGH_M[i]);
        const ColliderId id = colliders_add(&sim->colliders, &block, &SURFACE_WOOD);
        CHECK(sword_has_room(&sim->sword, &sim->gait.body, &sim->colliders, MOVE_LOW_CUT) ==
              (i == 0));
        colliders_remove(&sim->colliders, id);
    }
}

/* A post in the way: the blade sticks in the thick one and she gets it back, as in her other cuts.
 */
TEST_F(Mower, thick_post_holds_the_low_blade_and_lets_it_go) {
    const Shape post = shape_post((Vec3){ START_E_M + 1.25f, START_N_M, 0 }, 0.08f, 2);
    REQUIRE(colliders_add(&fixture->sim.colliders, &post, &SURFACE_WOOD) != COLLIDER_NONE);
    on_guard(fixture);
    press_attack(fixture, true);
    int32_t stuck = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step(fixture);
        stuck += fixture->sim.sword.stuck_s > 0;
    }
    CHECK(stuck > 0 && stuck < SIM_HZ / 2);
    CHECK_INT(fixture->sim.sword.move, MOVE_GUARD);
}

static bool mower_setup(Mower *fixture) {
    if (!sim_init(&fixture->sim, &(SimConfig){ .seed = 4 })) {
        return false;
    }
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    const Vec3 start = { START_E_M, START_N_M, 0 };
    sim_set_hero(&fixture->sim, world_add_entity(&fixture->sim.world, start, 0.22f, 1.65f));
    fixture->in = input_neutral();
    wait_steps(fixture, 10);
    return true;
}

static void mower_teardown(Mower *fixture) {
    sim_shutdown(&fixture->sim);
}

static void sow(Mower *f, uint8_t length_cm) {
    plant_evenly(&f->sim.grass, length_cm, length_cm);
    f->sim.grass.is_sown = true;
    grass_fields_changed(&f->sim.grass);
}

static void step(Mower *f) {
    sim_step(&f->sim, &f->in);
    memset(f->in.pressed, 0, sizeof f->in.pressed);
}

static void press_attack(Mower *f, bool crouches) {
    f->in.held[ACT_CROUCH] = crouches;
    f->in.pressed[ACT_ATTACK] = true;
    step(f);
    f->in.held[ACT_CROUCH] = false;
}

static void wait_steps(Mower *f, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        step(f);
    }
}

static void on_guard(Mower *f) {
    press_attack(f, false);
    wait_steps(f, 2 * SIM_HZ);
}

/* through where she stands, up by `rise` a metre that way */
static void tilt_the_ground(Mower *f, float rise, float towards_rad) {
    Terrain *land = &f->sim.terrain;
    const Vec2 up = { rise * cosf(towards_rad), rise * sinf(towards_rad) };
    for (int32_t y = 0; y < land->posts_y; y++) {
        for (int32_t x = 0; x < land->posts_x; x++) {
            land->height[x + y * land->posts_x] =
                up.x * ((float)x - START_E_M) + up.y * ((float)y - START_N_M);
        }
    }
    terrain_update_height_bounds(land);
    sim_place_hero(&f->sim, (Vec2){ START_E_M, START_N_M });
}

/* below 0: so deep in */
static float between_arms_and_thighs_m(const Skeleton *body) {
    const Vec3 *joint = body->joint;
    float gap_m = 1;
    for (int32_t i = 0; i < 4 * 11 * 11; i++) {
        const int32_t arm = i % 2, leg = i / 2 % 2;
        const float up = (float)(i / 4 % 11) / 10, down = (float)(i / 44) / 10;
        const Vec3 a = vec3_lerp(joint[JOINT_ELBOW + arm], joint[JOINT_WRIST + arm], up);
        const Vec3 b = vec3_lerp(joint[JOINT_HIP + leg], joint[JOINT_KNEE + leg], down);
        const float thick_m = lerpf(SLEEVE_M[0], SLEEVE_M[1], up) + lerpf(LEG_M[0], LEG_M[1], down);
        gap_m = fminf(gap_m, vec3_len(vec3_sub(a, b)) - thick_m);
    }
    return gap_m;
}

static float knee_bend_deg(const HeroGait *gait, int32_t side) {
    const Skeleton *body = &gait->body;
    const Vec3 knee = body->joint[JOINT_KNEE + side];
    const Vec3 thigh = vec3_norm(vec3_sub(knee, hero_pose_hip(gait, side)));
    const Vec3 shin = vec3_norm(vec3_sub(body->joint[JOINT_ANKLE + side], knee));
    return acosf(vec3_dot(thigh, shin)) * 180 / PI_F;
}

static Vec2 from_her(GroundCell cell) {
    return vec2_sub(ground_cell_centre(cell), (Vec2){ START_E_M, START_N_M });
}
