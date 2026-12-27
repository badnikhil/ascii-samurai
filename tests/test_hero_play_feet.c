#include "check.h"

#include "clock.h"
#include "hero_play_fixture.h"
#include "sim.h"

#define STANDS_STEPS SIM_HZ

typedef struct { /* one key, from standing until she stands again */
    int32_t steps[SIDE_COUNT];
    float highest_m, farthest_back_m, most_twist_rad;
} LegWork;

typedef struct {
    int32_t steps;
    float up_m, deep_m;
} Flight;

typedef struct { /* the most of each on the way over a flight */
    float highest_m, came_m;
    float off_top_m; /* a foot set down so far from the top of the step it stands on */
    float slid_m, ankle_mps, hips_mps;
    float hips_jerk_m; /* change of their speed in one step, metres a step */
    int32_t set_down, in_air;
} Climb;

static const Player WALKER = { false, false, true };

static LegWork press(Play *p, float way_rad, int32_t steps);
static Climb climb_over(Play *p, const Flight *flight, const Input *key);
static float turned_against_hips(const HeroGait *gait, int32_t side);

FIXTURE(Play, play_setup, play_teardown)

/* the ball while the heel is up or the sole lies flat; no foot turns where it stands either */
TEST_F(Play, no_foot_slides_on_the_ground) {
    float farthest_m = 0, widest_rad = 0;
    for (int32_t ground = 0; ground < GROUND_COUNT; ground++) {
        shape_ground(fixture, (Ground)ground);
        for (int32_t step = 0; step < PLAY_STEPS / 2; step++) {
            const Foot before[] = { fixture->sim.gait.foot[0], fixture->sim.gait.foot[1] };
            play_a_step(fixture, PLAYERS[1 + 2 * (step % 2)]);
            const HeroGait *gait = &fixture->sim.gait;
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                const Foot *foot = &gait->foot[side];
                if (!foot->planted || !before[side].planted) {
                    continue;
                }
                widest_rad = fmaxf(widest_rad, fabsf(foot->heading_rad - before[side].heading_rad));
                if (foot->pitch_rad <= 0 && before[side].pitch_rad <= 0) {
                    const Vec3 way = vec3_sub(gait->body.joint[JOINT_BALL + side],
                                              gait->body.prev[JOINT_BALL + side]);
                    farthest_m = fmaxf(farthest_m, vec3_len(way));
                }
            }
        }
    }
    CHECK(farthest_m < 1e-3f);
    CHECK_NEAR(widest_rad, 0, 0);
}

/* They step round with her. Only who turns to and fro within a quarter of a second twists her
 * legs. */
TEST_F(Play, her_feet_turn_with_her) {
    int32_t twisted = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, PLAYERS[1]);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const bool down = fixture->sim.gait.foot[side].planted;
            twisted += down && turned_against_hips(&fixture->sim.gait, side) > PI_F / 2;
        }
    }
    CHECK(twisted < PLAY_STEPS / 50);
}

/* one foot goes ahead, high enough to see, the other closes up; none is taken back */
TEST_F(Play, a_tap_is_one_step_of_her_legs) {
    for (int32_t steps = 1; steps <= 16; steps += 5) {
        const LegWork seen = press(fixture, 0, steps);
        CHECK_INT(seen.steps[SIDE_LEFT], 1);
        CHECK_INT(seen.steps[SIDE_RIGHT], 1);
        CHECK(seen.highest_m > 0.035f);
        CHECK(seen.farthest_back_m < 0.01f);
    }
}

/* on the spot: both feet step, ahead of the turn, and none is left pointing backwards */
TEST_F(Play, a_tap_behind_her_turns_her_step_by_step) {
    for (int32_t i = 1; i <= 8; i++) {
        const LegWork seen = press(fixture, (float)(i % 2) * PI_F, 5);
        CHECK(seen.steps[SIDE_LEFT] > 0 && seen.steps[SIDE_RIGHT] > 0);
        CHECK(seen.steps[SIDE_LEFT] + seen.steps[SIDE_RIGHT] <= 4);
        CHECK(seen.highest_m > 0.02f);
        CHECK(seen.most_twist_rad < 1.75f);
    }
}

/* A foot on its way as the key is let go comes down where she will come to rest. One that was down
 * already may have to come back a little. */
TEST_F(Play, few_stops_take_a_foot_back) {
    const int32_t stops = test_share(40);
    int32_t taken_back = 0;
    for (int32_t i = 0; i < stops; i++) {
        const LegWork seen = press(fixture, 0, 120 + i % (2 * SIM_HZ));
        taken_back += seen.farthest_back_m > 0.03f;
        CHECK(seen.farthest_back_m < 0.2f);
    }
    CHECK(taken_back <= stops / 4);
}

/* a foot that comes down a moment before its time stays for its stance */
TEST_F(Play, no_foot_only_touches_the_ground_on_the_way_to_a_sprint) {
    int32_t down[SIDE_COUNT] = { SIM_HZ, SIM_HZ }, in_air = 0, longest = 0;
    for (int32_t step = 0; step < 3 * SIM_HZ; step++) {
        Input in = { .move = { 1, 0 } };
        in.held[ACT_RUN] = step != RELEASE_STEPS;
        in.pressed[ACT_RUN] = step == 0 || step == RELEASE_STEPS + 1;
        sim_step(&fixture->sim, &in);
        const Foot *foot = fixture->sim.gait.foot;
        in_air = foot[SIDE_LEFT].planted || foot[SIDE_RIGHT].planted ? 0 : in_air + 1;
        longest = in_air > longest ? in_air : longest;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            CHECK(foot[side].planted || down[side] == 0 || down[side] > 4);
            down[side] = foot[side].planted ? down[side] + 1 : 0;
        }
    }
    CHECK(sim_hero_motion(&fixture->sim).vel.x > 6);
    CHECK(longest <= SIM_HZ / 4);
}

/* A walker has a foot on the ground. Only when she is turned back in the middle of a step she may
 * have to let go of it, and then catches herself with the other within a sixth of a second. */
TEST_F(Play, a_walker_keeps_a_foot_on_the_ground) {
    int32_t none = 0, longest = 0, now = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, WALKER);
        const Foot *foot = fixture->sim.gait.foot;
        now = foot[SIDE_LEFT].planted || foot[SIDE_RIGHT].planted ? 0 : now + 1;
        longest = now > longest ? now : longest;
        none += now > 0;
    }
    CHECK(longest <= SIM_HZ / 6);
    CHECK(none < PLAY_STEPS / 100);
}

/* uphill and down too: a foot that finds no ground in reach waits over it, it does not begin a new
 * step in the air */
TEST_F(Play, every_step_ends_on_the_ground) {
    int32_t begun_anew = 0;
    shape_ground(fixture, HILLS);
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        const HeroGait *gait = &fixture->sim.gait;
        const Foot before[] = { gait->foot[SIDE_LEFT], gait->foot[SIDE_RIGHT] };
        play_a_step(fixture, PLAYERS[1]);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *foot = &gait->foot[side];
            const bool stays_up = !foot->planted && !before[side].planted && !gait->airborne;
            begun_anew += stays_up && before[side].swing > 0.5f && foot->swing < 0.1f;
        }
    }
    CHECK_INT(begun_anew, 0);
}

/* nor does a foot on its way go through the ground */
TEST_F(Play, no_foot_goes_below_the_ground) {
    float lowest_m = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, PLAYERS[2]);
        const Vec3 *joint = fixture->sim.gait.body.joint;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            lowest_m = fminf(lowest_m, joint[JOINT_BALL + side].z);
            lowest_m = fminf(lowest_m, joint[JOINT_ANKLE + side].z);
        }
    }
    CHECK_NEAR(lowest_m, 0, 0.002);
}

/* a low stone, a flight of the village's and a high block, at a walk and at a run: every foot comes
 * down on a top, none slides, and her hips do not jump */
TEST_F(Play, she_goes_up_and_down_steps_in_her_gait) {
    static const Flight FLIGHTS[] = { { 1, 0.08f, 0.6f }, { 3, 0.21f, 0.36f }, { 1, 0.42f, 1 } };
    static const float ANKLE_MPS[] = { 6.5f, 8, 18, 12, 12, 12 }; /* a swinging foot */
    for (int32_t i = 0; i < 6; i++) {
        put_in_the_middle(fixture);
        Input key = { .move = { 1, 0 } };
        key.held[ACT_RUN] = i >= 3;
        const Climb c = climb_over(fixture, &FLIGHTS[i % 3], &key);
        CHECK(c.came_m >= 2);
        CHECK(c.off_top_m < 1e-3f);
        CHECK(c.slid_m == 0);
        CHECK(c.set_down >= 6);
        const bool runs = i >= 3;
        CHECK(runs || c.in_air == 0);
        CHECK(c.ankle_mps < ANKLE_MPS[i]);
        CHECK(c.hips_mps < (runs ? 2.5f : 1.3f));
        CHECK(c.hips_jerk_m < (runs ? 0.016f : 0.006f));
    }
}

/* the feet along the way of the key */
static LegWork press(Play *p, float way_rad, int32_t steps) {
    const Vec2 way = { cosf(way_rad), sinf(way_rad) };
    const Input key = { .move = way }, none = { 0 };
    const HeroGait *gait = &p->sim.gait;
    LegWork seen = { 0 };
    put_in_the_middle(p);
    for (int32_t i = 0; i < 2 * STANDS_STEPS; i++) {
        sim_step(&p->sim, &none);
    }
    const float standing_m = gait->foot[SIDE_LEFT].ankle.z;
    for (int32_t i = 0; i < steps + 4 * STANDS_STEPS; i++) {
        const Foot before[] = { gait->foot[SIDE_LEFT], gait->foot[SIDE_RIGHT] };
        sim_step(&p->sim, i < steps ? &key : &none);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *foot = &gait->foot[side];
            seen.highest_m = fmaxf(seen.highest_m, foot->ankle.z - standing_m);
            if (foot->planted && !before[side].planted) {
                const Vec3 step = vec3_sub(foot->sole, before[side].sole);
                const float back_m = -(step.x * way.x + step.y * way.y);
                seen.steps[side]++;
                seen.farthest_back_m = fmaxf(seen.farthest_back_m, back_m);
            }
            if (foot->planted) {
                seen.most_twist_rad = fmaxf(seen.most_twist_rad, turned_against_hips(gait, side));
            }
        }
    }
    return seen;
}

/* Up a flight to a floor of 2 m and down one like it behind that, at one pace. */
static Climb climb_over(Play *p, const Flight *flight, const Input *key) {
    enum { STEPS_UP = 4 };
    Sim *sim = &p->sim;
    const Vec2 at = { MAP_POSTS / 2.0f, MAP_POSTS / 2.0f };
    const float floor_m = flight->up_m * (float)flight->steps;
    const float long_m = 2 + 2 * flight->deep_m * (float)(flight->steps - 1);
    ColliderId ids[STEPS_UP];
    for (int32_t i = 0; i < flight->steps; i++) {
        const Shape step = shape_wall((Vec3){ at.x + long_m / 2, at.y, 0 },
                                      (Vec2){ long_m / 2 - flight->deep_m * (float)i, 1 },
                                      flight->up_m * (float)(i + 1));
        ids[i] = colliders_add(&sim->colliders, &step, &SURFACE_WOOD);
        CHECK(ids[i] != COLLIDER_NONE);
    }
    sim_place_hero(sim, (Vec2){ at.x - 3, at.y });
    const HeroGait *gait = &sim->gait;
    const Entity *she = &sim->world.ents[sim->hero_entity];
    Climb seen = { 0 };
    float moved_m = 0;
    for (int32_t i = 0; i < 20 * SIM_HZ && she->pos.x < at.x + long_m + 2; i++) {
        const Foot before[] = { gait->foot[SIDE_LEFT], gait->foot[SIDE_RIGHT] };
        sim_step(sim, key);
        seen.highest_m = fmaxf(seen.highest_m, she->pos.z);
        const Vec3 *now = gait->body.joint, *was = gait->body.prev;
        const float rise_m = now[JOINT_PELVIS].z - was[JOINT_PELVIS].z;
        seen.hips_mps = fmaxf(seen.hips_mps, fabsf(rise_m) * SIM_HZ);
        seen.hips_jerk_m = i > 0 ? fmaxf(seen.hips_jerk_m, fabsf(rise_m - moved_m)) : 0;
        moved_m = rise_m;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *foot = &gait->foot[side];
            const float in_m = fminf(foot->sole.x - at.x, long_m - (foot->sole.x - at.x));
            const float on =
                clampf(floorf((in_m + 0.1f) / flight->deep_m) + 1, 0, (float)flight->steps);
            if (foot->planted && !before[side].planted) {
                seen.off_top_m = fmaxf(seen.off_top_m, fabsf(foot->sole.z - flight->up_m * on));
                seen.set_down++;
            }
            const Vec3 moved = vec3_sub(now[JOINT_ANKLE + side], was[JOINT_ANKLE + side]);
            seen.ankle_mps = fmaxf(seen.ankle_mps, vec3_len(moved) * SIM_HZ);
            if (foot->planted && before[side].planted) {
                seen.slid_m = fmaxf(seen.slid_m, vec3_len(vec3_sub(foot->sole, before[side].sole)));
            }
        }
        seen.in_air += !gait->foot[0].planted && !gait->foot[1].planted;
    }
    seen.came_m = she->pos.x - at.x - long_m;
    CHECK_NEAR(seen.highest_m, floor_m, 1e-3);
    for (int32_t i = 0; i < flight->steps; i++) {
        colliders_remove(&sim->colliders, ids[i]);
    }
    return seen;
}

static float turned_against_hips(const HeroGait *gait, int32_t side) {
    return fabsf(remainderf(gait->foot[side].heading_rad - gait->heading_rad, TAU_F));
}
