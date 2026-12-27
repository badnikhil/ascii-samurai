/* Minutes of random play with her real controller, keys changing at any moment: what must hold in
 * every step whatever she is asked to do. The numbers of steady walking and running are in
 * test_hero_gait.c. */
#include "check.h"

#include "clock.h"
#include "hero_play_fixture.h"
#include "sim.h"

static float jerk_of_a_blow(Play *p, int32_t steps);
static float hip_height(const Play *p);
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way);

FIXTURE(Play, play_setup, play_teardown)

/* Her head and trunk go with them: 2.5 cm are 2 pixels at the default zoom. Their speed changes by
 * little more either, so they do not start or stop with a jerk. What adds up to 3.04 cm in a long
 * play: a runner falls by 2.2 cm in the step after she has touched down, and going downhill her
 * hips sink by up to 0.9 cm more for the foot that comes next. */
TEST_F(Play, hips_never_jump) {
    for (int32_t ground = 0; ground < GROUND_COUNT; ground++) {
        shape_ground(fixture, (Ground)ground);
        for (int32_t i = 0; i < PLAYER_COUNT; i++) {
            float height_m = hip_height(fixture), moved_m = 0;
            float farthest_m = 0, hardest_m = 0;
            for (int32_t step = 0; step < PLAY_STEPS / 4; step++) {
                play_a_step(fixture, PLAYERS[i]);
                const float move_m = hip_height(fixture) - height_m;
                farthest_m = fmaxf(farthest_m, -move_m);
                hardest_m = fmaxf(hardest_m, fabsf(move_m - moved_m));
                moved_m = move_m;
                height_m = hip_height(fixture);
            }
            CHECK(farthest_m <= 0.031f);
            CHECK(hardest_m <= 0.045f);
        }
    }
}

/* a sprinter who is slowed down and jumps in the same step stays a runner until she lands */
TEST_F(Play, hips_do_not_jerk_when_she_jumps_out_of_a_blow) {
    for (int32_t moment = 0; moment < SIM_HZ / 3; moment++) { /* one step of hers */
        CHECK(jerk_of_a_blow(fixture, 3 * SIM_HZ + moment) <= 0.045f);
    }
}

/* A stick rolled round and round: she walks in a circle as evenly as straight on, and the tighter
 * it is, the less she goes up and down. Straight on that is 4.1 cm; at 1.6 to 1.9 rad/s, where the
 * quicker steps of a turn take over from those of her speed, up to 4.7. */
TEST_F(Play, she_walks_in_circles_without_bobbing) {
    const int32_t rates = test_share(20);
    for (int32_t i = 0; i < rates; i++) {
        const float turn_radps = 0.5f + 5 * (float)i / (float)rates;
        float top_m = 0, bottom_m = 9;
        put_in_the_middle(fixture);
        for (int32_t step = 0; step < 15 * SIM_HZ; step++) {
            const float way_rad = turn_radps * SIM_DT_S * (float)step;
            const Input in = { .move = { cosf(way_rad), sinf(way_rad) } };
            sim_step(&fixture->sim, &in);
            if (step >= 5 * SIM_HZ) {
                top_m = fmaxf(top_m, hip_height(fixture));
                bottom_m = fminf(bottom_m, hip_height(fixture));
            }
        }
        CHECK(top_m - bottom_m < (turn_radps < 4 ? 0.048f : 0.025f));
    }
}

/* both legs stay under her: she is never pulled along behind them, nor sits */
TEST_F(Play, hips_stay_up_and_a_foot_near_them) {
    int32_t low = 0, trailing = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, PLAYERS[1]);
        const Entity *she = &fixture->sim.world.ents[fixture->sim.hero_entity];
        const Vec3 *joint = fixture->sim.gait.body.joint;
        const Vec2 way = vec2_norm((Vec2){ she->vel.x, she->vel.y });
        float ahead_m = -INFINITY;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 leg = vec3_sub(joint[JOINT_ANKLE + side], joint[JOINT_HIP + side]);
            ahead_m = fmaxf(ahead_m, leg.x * way.x + leg.y * way.y);
        }
        low += hip_height(fixture) < 0.65f;
        trailing += ahead_m < -0.45f;
    }
    CHECK_INT(low, 0);
    CHECK(trailing <= PLAY_STEPS / 2000);
}

/* a key turns it by up to 180 degrees at once */
TEST_F(Play, head_never_snaps_round) {
    float widest_rad = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, PLAYERS[0]);
        const Skeleton *body = &fixture->sim.gait.body;
        const float cosine = vec3_dot(body->head.fwd, body->head_prev.fwd);
        widest_rad = fmaxf(widest_rad, acosf(clampf(cosine, -1, 1)));
    }
    CHECK(widest_rad < 15 * PI_F / 180);
    CHECK(widest_rad > 5 * PI_F / 180); /* it does turn */
}

/* knees bend forwards, elbows backwards, in every step */
TEST_F(Play, knees_and_elbows_bend_the_right_way) {
    float knee_m = INFINITY, elbow_m = INFINITY;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, PLAYERS[step / (PLAY_STEPS / 2)]);
        const Skeleton *body = &fixture->sim.gait.body;
        const Vec3 *j = body->joint, back = vec3_scale(body->chest.fwd, -1);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            knee_m = fminf(knee_m, off_the_line(j[JOINT_HIP + side], j[JOINT_KNEE + side],
                                                j[JOINT_ANKLE + side], body->pelvis.fwd));
            elbow_m = fminf(elbow_m, off_the_line(j[JOINT_SHOULDER + side], j[JOINT_ELBOW + side],
                                                  j[JOINT_WRIST + side], back));
        }
    }
    CHECK(knee_m > -0.001f); /* a straight leg */
    CHECK(elbow_m > 0.005f);
}

/* everything above the legs goes with her; a leg may be thrown forward, but it does not leap */
TEST_F(Play, no_joint_leaps) {
    float trunk_m = 0, leg_m = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, PLAYERS[1]);
        const Entity *she = &fixture->sim.world.ents[fixture->sim.hero_entity];
        const Vec3 moved = vec3_sub(she->pos, she->prev);
        const Skeleton *body = &fixture->sim.gait.body;
        for (int32_t i = 0; i < JOINT_COUNT; i++) {
            const Vec3 way = vec3_sub(vec3_sub(body->joint[i], body->prev[i]), moved);
            float *most_m = i < JOINT_HIP ? &trunk_m : &leg_m;
            *most_m = fmaxf(*most_m, vec3_len(way));
        }
    }
    CHECK(trunk_m < 8 * SIM_DT_S);
    CHECK(leg_m < 20 * SIM_DT_S);
}

/* She sprints for so many steps, is at a walk within the next one and jumps in it: the most by
 * which the speed of her hips changes then, in metres a step. */
static float jerk_of_a_blow(Play *p, int32_t steps) {
    Input in = { .move = { 1, 0 } };
    put_in_the_middle(p);
    for (int32_t i = 0; i < steps; i++) {
        in.held[ACT_RUN] = i != 1; /* tapped, then held */
        in.pressed[ACT_RUN] = i == 0 || i == 2;
        sim_step(&p->sim, &in);
    }
    const Skeleton *body = &p->sim.gait.body;
    const Entity *she = &p->sim.world.ents[p->sim.hero_entity];
    float height_m = hip_height(p), most_m = 0;
    float moved_m = height_m - (body->prev[JOINT_PELVIS].z - she->prev.z);
    p->sim.world.ents[p->sim.hero_entity].vel = (Vec3){ HERO_WALK_MPS, 0, 0 };
    in = (Input){ .move = { 1, 0 } };
    in.pressed[ACT_JUMP] = true;
    for (int32_t i = 0; i < SIM_HZ / 4; i++) {
        sim_step(&p->sim, &in);
        in.pressed[ACT_JUMP] = false;
        const float move_m = hip_height(p) - height_m;
        most_m = fmaxf(most_m, fabsf(move_m - moved_m));
        moved_m = move_m;
        height_m = hip_height(p);
    }
    return most_m;
}

static float hip_height(const Play *p) {
    return p->sim.gait.body.joint[JOINT_PELVIS].z - sim_hero_motion(&p->sim).pos.z;
}

/* how far the middle joint lies off the line between the other two, along `way` */
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way) {
    const Vec3 line = vec3_norm(vec3_sub(end, root)), bend = vec3_sub(middle, root);
    return vec3_dot(vec3_sub(bend, vec3_scale(line, vec3_dot(bend, line))), way);
}
