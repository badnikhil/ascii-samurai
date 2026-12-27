/* The gait against the relations it is built on and against what can be seen of it: joints and
 * feet, never its inner state where the joints tell the same. */
#include "check.h"

#include "clock.h"
#include "hero_gait.h"
#include "hero_gait_fixture.h"
#include "physics_constants.h"

static Vec2 varied_velocity(int32_t step);
static float natural_step_m(float speed_mps);

FIXTURE(Walker, walker_setup, walker_teardown)

/* Alexander 1976: stride = 2.3 l (v^2 / (g l))^0.3, up to 3.1 steps a second. At every speed of the
 * settings, and of a sprint down a slope: a rule that is right at a walk may double the steps of a
 * fast walk. */
TEST_F(Walker, cadence_and_step_length_follow_the_speed) {
    for (int32_t i = 3; i <= 33; i++) {
        const float v = 0.25f * (float)i;
        const Stretch seen = watch(fixture, v, 12);
        const float steps_per_s = fminf(v / natural_step_m(v), 3.1f);
        CHECK_REL(seen.steps_per_s, steps_per_s, 0.05);
        CHECK_REL(seen.step_m, v / steps_per_s, 0.05);
    }
}

/* the numbers a watcher can count: about 2.1 steps a second of 0.63 m */
TEST_F(Walker, walk_of_1_35_mps_has_the_steps_of_the_book) {
    const Stretch seen = watch(fixture, 1.35f, 12);
    CHECK_NEAR(seen.steps_per_s, 2.14, 0.1);
    CHECK_NEAR(seen.step_m, 0.632, 0.02);
}

/* twice a stride up and down by 0.7 of what a stiff leg would give, 4.1 cm; the swinging limbs
 * take a little off */
TEST_F(Walker, walking_hips_vault_twice_a_stride_by_four_centimetres) {
    const Stretch seen = watch(fixture, 1.35f, 12);
    CHECK_NEAR(seen.com_top_m - seen.com_bottom_m, 0.041, 0.008);
    CHECK_NEAR((float)seen.com_tops / seen.seconds, seen.steps_per_s, 0.1);
}

/* inverted pendulum: highest over the standing leg, lowest with both feet down */
TEST_F(Walker, walking_com_is_highest_with_one_foot_down) {
    move_for(fixture, (Vec2){ 1.35f, 0 }, SETTLE_STEPS);
    float single_m = 0, twin_m = 0;
    int32_t singles = 0, twins = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        move_on(fixture, (Vec2){ 1.35f, 0 });
        const bool both =
            fixture->gait.foot[SIDE_LEFT].planted && fixture->gait.foot[SIDE_RIGHT].planted;
        singles += !both;
        twins += both;
        *(both ? &twin_m : &single_m) += com_height(fixture);
    }
    /* duty factor 0.62; each stance may be a simulation step longer, 2 of 56 a stride */
    CHECK_NEAR((float)twins / (float)(singles + twins), 2 * 0.62 - 1 + 1 / 56.0, 1 / 56.0);
    CHECK(single_m / (float)singles > twin_m / (float)twins + 0.015f);
}

/* spring and mass: lowest halfway through the stance, highest in the air */
TEST_F(Walker, running_com_is_lowest_at_mid_stance) {
    move_for(fixture, (Vec2){ 4.5f, 0 }, SETTLE_STEPS);
    float lowest_m = 9, lowest_after_s = 0, contact_s = 0;
    int32_t strikes = 0, in_stance = 0, lowest_step = 0;
    float sum_low = 0, sum_contact = 0;
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        move_on(fixture, (Vec2){ 4.5f, 0 });
        const bool down =
            fixture->gait.foot[SIDE_LEFT].planted || fixture->gait.foot[SIDE_RIGHT].planted;
        if (down) {
            const float height_m = com_height(fixture);
            lowest_step = height_m < lowest_m ? in_stance : lowest_step;
            lowest_m = fminf(lowest_m, height_m);
            in_stance++;
        } else if (in_stance > 0) {
            if (strikes++ > 0) { /* the first stance may have begun before the watch */
                sum_low += (float)lowest_step + 0.5f;
                sum_contact += (float)in_stance;
            }
            in_stance = 0;
            lowest_m = 9;
        }
    }
    lowest_after_s = sum_low / (float)(strikes - 1) * SIM_DT_S;
    contact_s = sum_contact / (float)(strikes - 1) * SIM_DT_S;
    /* the foot is down up to one step of the clock early, and that is a twelfth of the stance */
    CHECK_NEAR(lowest_after_s / contact_s, 0.55, 0.1);
    CHECK_NEAR(contact_s, 0.18, 0.02); /* 0.80 m of ground at 4.5 m/s */
}

/* a runner's hips fall and rise by 5 to 10 cm, and she flies between steps */
TEST_F(Walker, running_has_a_flight_and_a_bounce) {
    const Stretch seen = watch(fixture, 4.5f, 12);
    CHECK_NEAR(seen.com_top_m - seen.com_bottom_m, 0.07, 0.02);
    CHECK_NEAR(seen.airborne, 0.44, 0.06); /* 1 - 2 x duty: 0.80 m of a 2.90 m stride each */
    CHECK_NEAR(watch(fixture, 6.5f, 12).airborne, 0.60, 0.03);
    CHECK_NEAR(watch(fixture, 1.35f, 6).airborne, 0, 0.0);
}

/* 61.5 degrees of 20 women at 1.32 m/s; a runner folds the leg to more than a right angle */
TEST_F(Walker, knee_folds_as_the_leg_swings_through) {
    CHECK_NEAR(watch(fixture, 1.35f, 6).knee_swing_rad * 180 / PI_F, 61.5, 6);
    const float running = watch(fixture, 4.5f, 6).knee_swing_rad * 180 / PI_F;
    CHECK_NEAR(running, 115, 8);
}

TEST_F(Walker, bones_keep_their_lengths_whatever_she_does) {
    for (int32_t step = 0; step < 30 * SIM_HZ; step++) {
        move_on(fixture, varied_velocity(step));
        check_bone_lengths(fixture);
    }
}

/* Toes up a foot turns on its heel, heel up on its ball: that point keeps its place from the plant
 * to the lift. */
TEST_F(Walker, planted_feet_do_not_slide) {
    Vec3 heel_at[SIDE_COUNT] = { 0 }, ball_at[SIDE_COUNT] = { 0 };
    bool heel_down[SIDE_COUNT] = { false }, ball_down[SIDE_COUNT] = { false };
    int32_t compared = 0;
    for (int32_t step = 0; step < 30 * SIM_HZ; step++) {
        move_on(fixture, varied_velocity(step));
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *foot = &fixture->gait.foot[side];
            const Vec3 ball = joint(fixture, JOINT_BALL, side);
            const Vec3 ankle = joint(fixture, JOINT_ANKLE, side);
            const float c = cosf(foot->pitch_rad), s = sinf(foot->pitch_rad);
            const float back_m = -HEEL_BACK_M * c + ANKLE_HEIGHT_M * s;
            const Vec3 heel = { ankle.x + cosf(foot->heading_rad) * back_m,
                                ankle.y + sinf(foot->heading_rad) * back_m,
                                ankle.z - HEEL_BACK_M * s - ANKLE_HEIGHT_M * c };
            const bool on_heel = foot->planted && foot->pitch_rad >= 0;
            const bool on_ball = foot->planted && foot->pitch_rad <= 0;
            if (on_heel && heel_down[side]) {
                CHECK_NEAR(vec3_len(vec3_sub(heel, heel_at[side])), 0, 0.002);
                compared++;
            }
            if (on_ball && ball_down[side]) {
                CHECK_NEAR(vec3_len(vec3_sub(ball, ball_at[side])), 0, 0.002);
                compared++;
            }
            heel_down[side] = on_heel;
            ball_down[side] = on_ball;
            heel_at[side] = heel;
            ball_at[side] = ball;
        }
    }
    CHECK(compared > 1000);
}

/* Half a stride later the other leg does the same: the pose mirrored in her line of travel. The
 * speed is the one whose half stride lasts a whole number of steps, 28. */
TEST_F(Walker, left_and_right_do_the_same_half_a_stride_apart) {
    float slow = 1, fast = 2;
    for (int32_t i = 0; i < 40; i++) {
        const float v = (slow + fast) / 2;
        *(v / natural_step_m(v) < SIM_HZ / 28.0f ? &slow : &fast) = v;
    }
    const float half_stride_m = slow * 28 / SIM_HZ, line_y_m = fixture->motion.pos.y;
    move_for(fixture, (Vec2){ slow, 0 }, SETTLE_STEPS);
    const Skeleton before = fixture->gait.body;
    move_for(fixture, (Vec2){ slow, 0 }, 28);
    for (int32_t pair = JOINT_SHOULDER; pair < JOINT_COUNT; pair += SIDE_COUNT) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 was = before.joint[pair + side];
            const Vec3 is = fixture->gait.body.joint[pair + (1 - side)];
            CHECK_NEAR(is.x - half_stride_m, was.x, 0.005);
            CHECK_NEAR(is.y - line_y_m, line_y_m - was.y, 0.005);
            CHECK_NEAR(is.z, was.z, 0.005);
        }
    }
}

/* Over the foot that is down alone the hips shift to its side, 2 cm at most, and are higher there;
 * and the hip of the leg that is ahead is ahead. */
TEST_F(Walker, hips_sway_and_turn_with_the_legs) {
    move_for(fixture, (Vec2){ 1.35f, 0 }, SETTLE_STEPS);
    const float line_y_m = fixture->motion.pos.y;
    float farthest_m = 0, turned = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        move_on(fixture, (Vec2){ 1.35f, 0 });
        const Vec3 hips =
            vec3_sub(joint(fixture, JOINT_HIP, SIDE_LEFT), joint(fixture, JOINT_HIP, SIDE_RIGHT));
        const Vec3 feet = vec3_sub(joint(fixture, JOINT_ANKLE, SIDE_LEFT),
                                   joint(fixture, JOINT_ANKLE, SIDE_RIGHT));
        const float sway_m = joint(fixture, JOINT_PELVIS, SIDE_LEFT).y - line_y_m;
        const Foot *foot = fixture->gait.foot;
        farthest_m = fmaxf(farthest_m, fabsf(sway_m));
        turned += hips.x * feet.x;
        if (foot[SIDE_LEFT].planted != foot[SIDE_RIGHT].planted) {
            const float to_stance = foot[SIDE_LEFT].planted ? 1 : -1;
            CHECK(sway_m * to_stance > -0.002f);
            CHECK(hips.z * to_stance > -0.002f);
        }
    }
    CHECK_NEAR(farthest_m, 0.02, 0.002);
    CHECK(turned > 0);
}

/* each arm is with the other side's leg: forward when that is */
TEST_F(Walker, arms_swing_against_the_legs) {
    move_for(fixture, (Vec2){ 1.35f, 0 }, SETTLE_STEPS);
    float together = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        move_on(fixture, (Vec2){ 1.35f, 0 });
        const Vec3 middle = joint(fixture, JOINT_PELVIS, SIDE_LEFT);
        const float hand =
            joint(fixture, JOINT_HAND, SIDE_LEFT).x - joint(fixture, JOINT_HAND, SIDE_RIGHT).x;
        const float foot =
            joint(fixture, JOINT_ANKLE, SIDE_LEFT).x - joint(fixture, JOINT_ANKLE, SIDE_RIGHT).x;
        together += hand * foot;
        CHECK_NEAR(joint(fixture, JOINT_HEAD, SIDE_LEFT).x - middle.x, 0, 0.1);
    }
    CHECK(together < 0);
}

/* walking along a hillside each foot is on the ground under it, on the body's own ground elsewhere
 */
TEST_F(Walker, planted_feet_are_on_the_slope) {
    Terrain *t = &fixture->ground;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = 0.3f * (float)(i / t->posts_x) + 0.05f * (float)(i % t->posts_x);
    }
    terrain_update_height_bounds(t);
    fixture->motion.pos.z = terrain_height(t, fixture->motion.pos.x, fixture->motion.pos.y);
    hero_gait_stand(&fixture->gait, &fixture->motion, &(EntitySurroundings){ t, NULL });
    int32_t flat = 0;
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        move_on(fixture, (Vec2){ 1.35f, 0 });
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *foot = &fixture->gait.foot[side];
            if (foot->planted) {
                CHECK_NEAR(foot->sole.z, terrain_height(t, foot->sole.x, foot->sole.y), 0.005);
                flat++;
            }
        }
        check_bone_lengths(fixture);
    }
    CHECK(flat > 6 * SIM_HZ);
}

/* one step of a script gives one state, whatever build; and every part of the state is in the hash
 */
TEST_F(Walker, script_of_thirty_seconds_ends_in_the_golden_state) {
    for (int32_t step = 0; step < 30 * SIM_HZ; step++) {
        move_on(fixture, varied_velocity(step));
    }
    CHECK_GOLDEN("gait_after_30_s", hero_gait_hash(&fixture->gait));
}

TEST_F(Walker, hash_sees_every_part_of_the_state) {
    HeroGait *g = &fixture->gait;
    Foot *foot = &g->foot[SIDE_RIGHT];
    float *numbers[] = {
        &foot->heading_rad, &foot->pitch_rad, &foot->swing,    &foot->lift_pitch_rad,
        &foot->ankle.x,     &foot->sole.y,    &foot->path.z,   &foot->path_vel.x,
        &foot->path_acc.y,  &g->phase,        &g->heading_rad, &g->facing_rad,
        &g->look_rad,       &g->run,          &g->vigour,      &g->vel.x,
        &g->accel.y,        &g->strives.x,    &g->strives.y,   &g->climb,
        &g->sink_m,         &g->sink_mps,     &g->hips_m,      &g->body.joint[JOINT_HEAD].z
    };
    bool *switches[] = { &foot->planted, &foot->may_lift, &g->running, &g->airborne };
    uint32_t hash = hero_gait_hash(g);
    for (size_t i = 0; i < sizeof numbers / sizeof numbers[0]; i++) {
        *numbers[i] += 0.5f;
        CHECK(hero_gait_hash(g) != hash);
        hash = hero_gait_hash(g);
    }
    for (size_t i = 0; i < sizeof switches / sizeof switches[0]; i++) {
        *switches[i] = !*switches[i];
        CHECK(hero_gait_hash(g) != hash);
        hash = hero_gait_hash(g);
    }
}

/* walking, running, sprinting, stops, turns on the spot and in full run, each set in one step, and
 * back again, so she stays on the map */
static Vec2 varied_velocity(int32_t step) {
    static const Vec2 LEGS[] = { { 1.35f, 0 },       { 4.5f, 0 },  { 0, 0 },    { 0, 1.35f },
                                 { -4.5f, 0 },       { 6.5f, 0 },  { 0.3f, 0 }, { 0, 0 },
                                 { -0.95f, -0.95f }, { 3, -2 },    { -3, 2 },   { 0, 0 },
                                 { 0.6f, 0 },        { 0, -4.5f }, { 0, 4.5f } };
    return LEGS[(step / 53) % (int32_t)(sizeof LEGS / sizeof LEGS[0])];
}

static float natural_step_m(float speed_mps) {
    return 0.5f * 2.3f * LEG_M * powf(speed_mps * speed_mps / (GRAVITY_MPS2 * LEG_M), 0.3f);
}

TEST(recorded_stride_goes_over_from_its_end_to_its_beginning) {
    HeroWalk walk;
    for (int32_t i = 0; i < WALK_MOMENTS; i++) {
        walk.at[i] = (WalkMoment){ .sway_m = sinf(TAU_F * (float)i / WALK_MOMENTS) };
    }
    for (float phase = 0; phase < 1; phase += 0.003f) {
        CHECK_NEAR(hero_walk_at(&walk, phase).sway_m, sinf(TAU_F * phase), 3e-3f);
    }
}

TEST(standing_goes_on_without_a_leap_at_either_end) {
    static HeroWalk walk;
    for (int32_t i = 0; i < REST_MOMENTS; i++) {
        walk.rest[i].sway_m = (float)i;
    }
    float before = hero_rest_at(&walk, 0).sway_m;
    for (float t = 0; t < 4 * REST_LONG_S; t += 1 / 60.0f) {
        const float now = hero_rest_at(&walk, t).sway_m;
        CHECK(fabsf(now - before) < 0.2f && now >= 0 && now <= REST_MOMENTS - 1);
        before = now;
    }
}
