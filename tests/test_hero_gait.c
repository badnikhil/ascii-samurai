/* The gait against the relations it is built on and against what can be seen of it: joints and
 * feet, never its inner state where the joints tell the same. */
#include "check.h"

#include "clock.h"
#include "hero_gait.h"
#include "physics_constants.h"

#define LEG_M 0.8745f /* hip height, 0.530 of 1.65 m */
#define SETTLE_STEPS (4 * SIM_HZ)
#define RUN_START_X_M 5.0f

typedef struct {
    Terrain ground;
    HeroGait gait;
    HeroMotion motion;
} Walker;

typedef struct { /* a stretch of walking or running straight on at one speed */
    float steps_per_s, step_m;
    float com_top_m, com_bottom_m;
    int32_t com_tops;     /* how often her centre of mass was highest */
    float airborne;       /* part of the time with both feet off the ground */
    float knee_swing_rad; /* the most a knee bent in the air */
    float seconds;
} Stretch;

static bool walker_setup(Walker *fixture);
static void walker_teardown(Walker *fixture);
static void move_on(Walker *w, Vec2 vel_mps);
static void move_for(Walker *w, Vec2 vel_mps, int32_t steps);
static float jump(Walker *w, Vec2 vel_mps);
static Stretch watch(Walker *w, float speed_mps, float seconds);
static float com_height(const Walker *w);
static float knee_bend(const Walker *w, int32_t side);
static Vec3 joint(const Walker *w, Joint pair, int32_t side);
static float length_between(const Walker *w, Joint a, int32_t side_a, Joint b, int32_t side_b);
static void check_bone_lengths(const Walker *w);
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

/* told to look the other way she steps round on the spot, the head first, and her feet follow */
TEST_F(Walker, she_turns_on_the_spot_to_where_she_faces) {
    fixture->motion.facing_rad = 2.5f;
    move_for(fixture, (Vec2){ 0, 0 }, 6);
    const HeroGait *g = &fixture->gait;
    const float head = atan2f(g->body.head.fwd.y, g->body.head.fwd.x);
    const float chest = atan2f(g->body.chest.fwd.y, g->body.chest.fwd.x);
    CHECK(head > chest + 0.3f && chest > 0.3f);
    move_for(fixture, (Vec2){ 0, 0 }, 2 * SIM_HZ);
    CHECK_NEAR(atan2f(g->body.chest.fwd.y, g->body.chest.fwd.x), 2.5, 0.02);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 toes =
            vec3_sub(joint(fixture, JOINT_BALL, side), joint(fixture, JOINT_ANKLE, side));
        CHECK(g->foot[side].planted);
        CHECK_NEAR(atan2f(toes.y, toes.x), 2.5f + 0.21f * side_sign(side), 0.36);
    }
}

/* the last step is short, the feet come together, and then nothing moves any more */
TEST_F(Walker, after_a_stop_she_stands_with_her_feet_together) {
    const float speeds_mps[] = { 1.35f, 4.5f };
    for (int32_t i = 0; i < 2; i++) {
        move_for(fixture, (Vec2){ speeds_mps[i], 0 }, SETTLE_STEPS + 7);
        move_for(fixture, (Vec2){ 0, 0 }, 2 * SIM_HZ);
        const Vec3 left = joint(fixture, JOINT_ANKLE, SIDE_LEFT);
        const Vec3 right = joint(fixture, JOINT_ANKLE, SIDE_RIGHT);
        CHECK(fixture->gait.foot[SIDE_LEFT].planted && fixture->gait.foot[SIDE_RIGHT].planted);
        CHECK_NEAR(left.x, right.x, 0.15);
        CHECK_NEAR(left.y - right.y, 0.17, 0.08);
        CHECK_NEAR((left.x + right.x) / 2, fixture->motion.pos.x, 0.08);
        move_for(fixture, (Vec2){ 0, 0 }, SIM_HZ);
        const Vec3 hand = joint(fixture, JOINT_HAND, SIDE_LEFT);
        move_on(fixture, (Vec2){ 0, 0 });
        CHECK_NEAR(vec3_len(vec3_sub(joint(fixture, JOINT_HAND, SIDE_LEFT), hand)), 0, 1e-4);
        CHECK_NEAR(joint(fixture, JOINT_ANKLE, SIDE_LEFT).x, left.x, 1e-4);
    }
}

/* Stopped dead with both feet where they belong, at any point of her stride and still in full
 * swing: hips and arms go by the stride, so it must not leap to where it waits for the next step.
 */
TEST_F(Walker, stride_does_not_leap_when_she_comes_to_rest) {
    move_for(fixture, (Vec2){ 0, 0 }, SETTLE_STEPS);
    const HeroGait stands = fixture->gait;
    for (int32_t i = 0; i < 20; i++) {
        const float at = (float)i / 20;
        fixture->gait = stands;
        fixture->gait.phase = at;
        fixture->gait.vigour = 1;
        move_on(fixture, (Vec2){ 0, 0 });
        CHECK_NEAR(remainderf(fixture->gait.phase - at, 1), 0, 0.06); /* 0.03 at a run */
        move_for(fixture, (Vec2){ 0, 0 }, SIM_HZ);
        CHECK_NEAR(remainderf(fixture->gait.phase - stands.phase, 1), 0, 1e-3);
    }
}

/* Into every push: forward to speed up, inwards in a bend. 0.6 a / g of 0.53 m of trunk, of which
 * the lower half leans half as far: 5 cm at 2 m/s^2, 7 cm at 3. */
TEST_F(Walker, she_leans_into_what_pushes_her) {
    move_for(fixture, (Vec2){ 3, 0 }, SETTLE_STEPS);
    const float steady_m =
        joint(fixture, JOINT_NECK, SIDE_LEFT).x - joint(fixture, JOINT_PELVIS, SIDE_LEFT).x;
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        move_on(fixture, (Vec2){ 3 + (float)i * SIM_DT_S * 2, 0 });
    }
    const float pushing_m =
        joint(fixture, JOINT_NECK, SIDE_LEFT).x - joint(fixture, JOINT_PELVIS, SIDE_LEFT).x;
    CHECK_NEAR(pushing_m - steady_m, 0.052, 0.012);
    const float turn_radps = 1; /* 3 m/s round a circle of 3 m, to the left: 3 m/s^2 */
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        const float way = (float)i * SIM_DT_S * turn_radps;
        move_on(fixture, (Vec2){ 3 * cosf(way), 3 * sinf(way) });
    }
    const Vec3 lean =
        vec3_sub(joint(fixture, JOINT_NECK, SIDE_LEFT), joint(fixture, JOINT_PELVIS, SIDE_LEFT));
    const float way = 2 * turn_radps;
    CHECK_NEAR(-lean.x * sinf(way) + lean.y * cosf(way), 0.077, 0.015);
}

/* Froude number v^2 / (g l) = 0.5 is 2.07 m/s; 0.1 m/s either way of it she keeps what she does */
TEST_F(Walker, she_changes_to_a_run_at_froude_one_half) {
    const float change_mps = sqrtf(0.5f * GRAVITY_MPS2 * LEG_M);
    const struct {
        float speed_mps;
        bool flies;
    } runs[] = { { change_mps + 0.05f, false },
                 { change_mps + 0.15f, true },
                 { change_mps - 0.05f, true },
                 { change_mps - 0.15f, false } };
    for (int32_t i = 0; i < 4; i++) {
        CHECK((watch(fixture, runs[i].speed_mps, 4).airborne > 0.05f) == runs[i].flies);
    }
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
    hero_gait_stand(&fixture->gait, &fixture->motion, t);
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

TEST_F(Walker, both_feet_come_down_out_of_a_jump_on_the_spot) {
    move_for(fixture, (Vec2){ 0, 0 }, SIM_HZ);
    const float highest_ankle_m = jump(fixture, (Vec2){ 0, 0 });
    CHECK(highest_ankle_m > 0.8f);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        CHECK(fixture->gait.foot[side].planted);
        CHECK_NEAR(joint(fixture, JOINT_BALL, side).z, 0, 0.01);
    }
}

/* She lands on the foot that is ahead and steps on with the other. Dragged along with both feet on
 * the ground she had her legs behind her. */
TEST_F(Walker, she_runs_on_out_of_a_running_jump) {
    const Vec2 run = { 4.5f, 0 };
    for (int32_t start = 0; start < 8; start++) { /* moments of the stride to jump at */
        move_for(fixture, run, SETTLE_STEPS / 4 + 5);
        jump(fixture, run);
        const Foot *foot = fixture->gait.foot;
        CHECK(foot[SIDE_LEFT].planted != foot[SIDE_RIGHT].planted);
        const int32_t first = foot[SIDE_LEFT].planted ? SIDE_LEFT : SIDE_RIGHT;
        move_for(fixture, run, 8); /* its stance has just begun: it carries her for 0.18 s */
        CHECK(foot[first].planted);
        for (int32_t i = 0; i < SIM_HZ; i++) {
            move_on(fixture, run);
            const float ahead_m = fmaxf(joint(fixture, JOINT_ANKLE, SIDE_LEFT).x,
                                        joint(fixture, JOINT_ANKLE, SIDE_RIGHT).x);
            CHECK(ahead_m > joint(fixture, JOINT_PELVIS, SIDE_LEFT).x - 0.35f);
        }
    }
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
    float *numbers[] = { &foot->heading_rad,
                         &foot->pitch_rad,
                         &foot->swing,
                         &foot->lift_pitch_rad,
                         &foot->ankle.x,
                         &foot->sole.y,
                         &foot->path.z,
                         &foot->path_vel.x,
                         &foot->path_acc.y,
                         &g->phase,
                         &g->heading_rad,
                         &g->facing_rad,
                         &g->look_rad,
                         &g->run,
                         &g->vigour,
                         &g->vel.x,
                         &g->accel.y,
                         &g->sink_m,
                         &g->sink_mps,
                         &g->hips_m,
                         &g->body.joint[JOINT_HEAD].z };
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

static bool walker_setup(Walker *fixture) {
    if (!terrain_init(&fixture->ground, 256, 64)) {
        return false;
    }
    fixture->motion = (HeroMotion){ .pos = { RUN_START_X_M, 31.3f, 0 }, .grounded = true };
    hero_gait_stand(&fixture->gait, &fixture->motion, &fixture->ground);
    return true;
}

static void walker_teardown(Walker *fixture) {
    terrain_shutdown(&fixture->ground);
}

static void move_on(Walker *w, Vec2 vel_mps) {
    HeroMotion *m = &w->motion;
    m->vel.x = vel_mps.x;
    m->vel.y = vel_mps.y;
    m->facing_rad = vec2_len(vel_mps) > 0 ? atan2f(vel_mps.y, vel_mps.x) : m->facing_rad;
    const float turn_rad = remainderf(m->facing_rad - m->heading_rad, TAU_F);
    m->turn_radps = clampf(turn_rad / 0.1f, -7, 7);
    m->heading_rad += m->turn_radps * SIM_DT_S;
    m->pos.x += vel_mps.x * SIM_DT_S;
    m->pos.y += vel_mps.y * SIM_DT_S;
    if (m->grounded) {
        m->pos.z = terrain_height(&w->ground, m->pos.x, m->pos.y);
    }
    hero_gait_step(&w->gait, m, &w->ground, SIM_DT_S);
}

static void move_for(Walker *w, Vec2 vel_mps, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        move_on(w, vel_mps);
    }
}

/* up at 4 m/s and down again; returns how high her left ankle came */
static float jump(Walker *w, Vec2 vel_mps) {
    HeroMotion *m = &w->motion;
    float highest_ankle_m = 0;
    m->grounded = false;
    m->vel.z = 4;
    while (!m->grounded) {
        m->vel.z -= GRAVITY_MPS2 * SIM_DT_S;
        m->pos.z = fmaxf(m->pos.z + m->vel.z * SIM_DT_S, 0);
        m->grounded = m->pos.z <= 0;
        m->vel.z = m->grounded ? 0 : m->vel.z;
        move_on(w, vel_mps);
        check_bone_lengths(w);
        highest_ankle_m = fmaxf(highest_ankle_m, joint(w, JOINT_ANKLE, SIDE_LEFT).z);
    }
    return highest_ankle_m;
}

/* straight on at one speed; the first seconds, in which she gets into it, do not count */
static Stretch watch(Walker *w, float speed_mps, float seconds) {
    const Vec2 vel = { speed_mps, 0 };
    Stretch seen = { .com_bottom_m = 9, .seconds = seconds };
    move_for(w, vel, SETTLE_STEPS);
    const int32_t steps = (int32_t)(seconds * SIM_HZ);
    float first_x_m = 0, last_x_m = 0, before_m = 9, now_m = 9;
    int32_t strikes = 0, in_air = 0;
    for (int32_t i = 0; i < steps; i++) {
        const bool was_planted[SIDE_COUNT] = { w->gait.foot[SIDE_LEFT].planted,
                                               w->gait.foot[SIDE_RIGHT].planted };
        move_on(w, vel);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            if (w->gait.foot[side].planted && !was_planted[side]) {
                last_x_m = w->gait.foot[side].sole.x;
                first_x_m = strikes++ == 0 ? last_x_m : first_x_m;
            }
            if (!w->gait.foot[side].planted) {
                seen.knee_swing_rad = fmaxf(seen.knee_swing_rad, knee_bend(w, side));
            }
        }
        in_air += !w->gait.foot[SIDE_LEFT].planted && !w->gait.foot[SIDE_RIGHT].planted;
        const float next_m = com_height(w);
        seen.com_tops += now_m > before_m && now_m >= next_m && i > 1;
        before_m = now_m;
        now_m = next_m;
        seen.com_top_m = fmaxf(seen.com_top_m, next_m);
        seen.com_bottom_m = fminf(seen.com_bottom_m, next_m);
    }
    seen.step_m = (last_x_m - first_x_m) / (float)(strikes - 1);
    seen.steps_per_s = speed_mps / seen.step_m;
    CHECK_NEAR((float)strikes / seconds, seen.steps_per_s, 1.5f / seconds + 0.01f);
    seen.airborne = (float)in_air / (float)steps;
    return seen;
}

static float com_height(const Walker *w) {
    return skeleton_com(&w->gait.body).z;
}

/* 0 with a straight leg */
static float knee_bend(const Walker *w, int32_t side) {
    const Vec3 knee = joint(w, JOINT_KNEE, side);
    const Vec3 thigh = vec3_norm(vec3_sub(knee, joint(w, JOINT_HIP, side)));
    const Vec3 shank = vec3_norm(vec3_sub(joint(w, JOINT_ANKLE, side), knee));
    return acosf(clampf(vec3_dot(thigh, shank), -1, 1));
}

static Vec3 joint(const Walker *w, Joint pair, int32_t side) {
    return w->gait.body.joint[joint_of(pair, side)];
}

static float length_between(const Walker *w, Joint a, int32_t side_a, Joint b, int32_t side_b) {
    return vec3_len(vec3_sub(joint(w, a, side_a), joint(w, b, side_b)));
}

/* the lengths of the table for 1.65 m, in metres */
static void check_bone_lengths(const Walker *w) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        CHECK_NEAR(length_between(w, JOINT_HIP, side, JOINT_KNEE, side), 0.40425, 0.001);
        CHECK_NEAR(length_between(w, JOINT_KNEE, side, JOINT_ANKLE, side), 0.40590, 0.001);
        CHECK_NEAR(length_between(w, JOINT_ANKLE, side, JOINT_BALL, side), 0.14053, 0.001);
        CHECK_NEAR(length_between(w, JOINT_SHOULDER, side, JOINT_ELBOW, side), 0.30690, 0.001);
        CHECK_NEAR(length_between(w, JOINT_ELBOW, side, JOINT_WRIST, side), 0.24090, 0.001);
        CHECK_NEAR(length_between(w, JOINT_WRIST, side, JOINT_HAND, side), 0.17820, 0.001);
    }
    CHECK_NEAR(length_between(w, JOINT_HIP, SIDE_LEFT, JOINT_HIP, SIDE_RIGHT), 0.176, 0.001);
    CHECK_NEAR(length_between(w, JOINT_SHOULDER, SIDE_LEFT, JOINT_SHOULDER, SIDE_RIGHT), 0.284,
               0.001);
    CHECK_NEAR(length_between(w, JOINT_PELVIS, SIDE_LEFT, JOINT_WAIST, SIDE_LEFT), 0.255, 0.001);
    CHECK_NEAR(length_between(w, JOINT_WAIST, SIDE_LEFT, JOINT_NECK, SIDE_LEFT), 0.275, 0.001);
    CHECK_NEAR(length_between(w, JOINT_NECK, SIDE_LEFT, JOINT_HEAD, SIDE_LEFT), 0.135, 0.001);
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
