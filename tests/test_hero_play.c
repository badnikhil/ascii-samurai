/* Minutes of random play with her real controller, keys changing at any moment: what must hold in
 * every step whatever she is asked to do. The numbers of steady walking and running are in
 * test_hero_gait.c. */
#include "check.h"

#include <string.h>

#include "clock.h"
#include "rng.h"
#include "sim.h"

#define PLAY_STEPS test_share(5 * 60 * SIM_HZ)
#define MAP_POSTS 256
#define EDGE_M 40.0f     /* nearer to the edge than this she is sent back */
#define JUMP_SHARE 0.15f /* of the changes of keys */
#define TAP_SHARE 0.3f   /* the key is held for less than a quarter of a second */
#define RELEASE_STEPS 6  /* between the two presses of a sprint */
#define STANDS_STEPS SIM_HZ

typedef struct {  /* who plays */
    bool at_once; /* walls and blows: every new speed within one step */
    bool jumps;
    bool walks; /* never touches the run key */
} Player;

typedef enum { LEVEL, HILLS, SLIDES, BAYS, GROUND_COUNT } Ground;

typedef struct {
    Sim sim;
    Rng rng;
    Input keys;
    float keys_for_s;   /* how long the keys stay as they are */
    int32_t sprints_in; /* steps until the run key is pressed again */
} Play;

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
static const Player PLAYERS[] = {
    { true, false, false }, { false, false, false }, { true, true, false }, { false, true, false }
};
enum { PLAYER_COUNT = sizeof PLAYERS / sizeof PLAYERS[0] };

static bool play_setup(Play *fixture);
static void play_teardown(Play *fixture);
static void shape_ground(Play *p, Ground ground);
static void put_in_the_middle(Play *p);
static void play_a_step(Play *p, Player player);
static void press_other_keys(Play *p, Player player);
static LegWork press(Play *p, float way_rad, int32_t steps);
static float jerk_of_a_blow(Play *p, int32_t steps);
static Climb climb_over(Play *p, const Flight *flight, const Input *key);
static float turned_against_hips(const HeroGait *gait, int32_t side);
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

static bool play_setup(Play *fixture) {
    const SimConfig config = { .seed = 11 };
    if (!sim_init_with_terrain(&fixture->sim, &config, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    Sim *sim = &fixture->sim;
    rng_seed(&fixture->rng, 11);
    const Vec3 middle = { MAP_POSTS / 2.0f, MAP_POSTS / 2.0f, 0 };
    sim_set_hero(sim, world_add_entity(&sim->world, middle, HERO_RADIUS_M, HERO_HEIGHT_M));
    shape_ground(fixture, LEVEL);
    return true;
}

static void play_teardown(Play *fixture) {
    sim_shutdown(&fixture->sim);
}

/* hills up to 20 degrees; up to 46, where she slides; bays too deep to wade through */
static void shape_ground(Play *p, Ground ground) {
    static const float STEEP_M[] = { 0, 1.2f, 3.5f, 4 }, LONG[] = { 1, 1, 1, 0.4f };
    Terrain *t = &p->sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        const float x = (float)(i % t->posts_x), y = (float)(i / t->posts_x);
        t->height[i] = STEEP_M[ground] * sinf(0.3f * LONG[ground] * (x - MAP_POSTS / 2.0f) + 1.2f) *
                       cosf(0.27f * LONG[ground] * (y - MAP_POSTS / 2.0f));
    }
    t->sea_level_m = ground == BAYS ? 0 : -100;
    terrain_update_height_bounds(t);
    put_in_the_middle(p);
}

/* Without her clothes: they follow her and move nothing, but take most of the time of a step. Their
 * own play is in test_hero_cloth.c. */
static void put_in_the_middle(Play *p) {
    sim_place_hero(&p->sim, (Vec2){ MAP_POSTS / 2.0f, MAP_POSTS / 2.0f });
    p->sim.outfit = (HeroCloth){ 0 };
}

static void play_a_step(Play *p, Player player) {
    Input *in = &p->keys;
    memset(in->pressed, 0, sizeof in->pressed);
    p->keys_for_s -= SIM_DT_S;
    if (p->sprints_in > 0 && --p->sprints_in == 0) {
        in->held[ACT_RUN] = in->pressed[ACT_RUN] = true;
    } else if (p->keys_for_s <= 0) {
        press_other_keys(p, player);
        Entity *she = &p->sim.world.ents[p->sim.hero_entity];
        if (player.at_once && she->grounded) {
            const float mps = in->held[ACT_RUN] ? HERO_SPRINT_MPS : HERO_WALK_MPS;
            she->vel = (Vec3){ in->move.x * mps, in->move.y * mps, 0 };
        }
    }
    sim_step(&p->sim, in);
}

/* stop, walk, run or sprint in one of eight directions, often straight back; now and then only for
 * a moment */
static void press_other_keys(Play *p, Player player) {
    Input *in = &p->keys;
    const Vec3 at = sim_hero_motion(&p->sim).pos;
    const Vec2 to_middle = { MAP_POSTS / 2.0f - at.x, MAP_POSTS / 2.0f - at.y };
    const float way_rad = (float)(rng_u32(&p->rng) % 8) * PI_F / 4;
    Vec2 way = { 0.999f * cosf(way_rad), 0.999f * sinf(way_rad) };
    if (vec2_len(to_middle) > MAP_POSTS / 2.0f - EDGE_M) {
        way = vec2_norm(to_middle);
    } else if (rng_u32(&p->rng) % 4 == 0) {
        way = vec2_scale(in->move, -1);
    }
    in->move = rng_u32(&p->rng) % 4 == 0 ? (Vec2){ 0, 0 } : way;
    const uint32_t gait = player.walks ? 0 : rng_u32(&p->rng) % 4;
    in->pressed[ACT_RUN] = gait > 0 && !in->held[ACT_RUN];
    in->held[ACT_RUN] = gait == 1 || gait == 2;
    p->sprints_in = gait == 3 ? RELEASE_STEPS : 0;
    in->pressed[ACT_JUMP] = player.jumps && rng_unit(&p->rng) < JUMP_SHARE;
    const bool taps = rng_unit(&p->rng) < TAP_SHARE;
    p->keys_for_s = taps ? rng_range(&p->rng, 0.02f, 0.25f) : rng_range(&p->rng, 0.25f, 1.5f);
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

static float hip_height(const Play *p) {
    return p->sim.gait.body.joint[JOINT_PELVIS].z - sim_hero_motion(&p->sim).pos.z;
}

/* how far the middle joint lies off the line between the other two, along `way` */
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way) {
    const Vec3 line = vec3_norm(vec3_sub(end, root)), bend = vec3_sub(middle, root);
    return vec3_dot(vec3_sub(bend, vec3_scale(line, vec3_dot(bend, line))), way);
}
