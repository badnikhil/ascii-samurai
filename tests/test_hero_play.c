/* Minutes of random play with her real controller, keys changing at any moment: what must hold in
 * every step whatever she is asked to do. The numbers of steady walking and running are in
 * test_hero_gait.c. */
#include "check.h"

#include <string.h>

#include "clock.h"
#include "rng.h"
#include "sim.h"

#define PLAY_STEPS (5 * 60 * SIM_HZ)
#define MAP_POSTS 256
#define EDGE_M 40.0f     /* nearer to the edge than this she is sent back */
#define JUMP_SHARE 0.15f /* of the changes of keys */
#define TAP_SHARE 0.3f   /* the key is held for less than a quarter of a second */
#define RELEASE_STEPS 6  /* between the two presses of a sprint */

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

static const Player WALKER = { false, false, true };
static const Player PLAYERS[] = {
    { true, false, false }, { false, false, false }, { true, true, false }, { false, true, false }
};
enum { PLAYER_COUNT = sizeof PLAYERS / sizeof PLAYERS[0] };

static bool play_setup(Play *fixture);
static void play_teardown(Play *fixture);
static void shape_ground(Play *p, Ground ground);
static void play_a_step(Play *p, Player player);
static void press_other_keys(Play *p, Player player);
static float hip_height(const Play *p);
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way);

FIXTURE(Play, play_setup, play_teardown)

/* Her head and trunk go with them: 2.5 cm are 2 pixels at the default zoom. Their speed changes by
 * little more either, so they do not start or stop with a jerk. */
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
            CHECK(farthest_m <= 0.03f);
            CHECK(hardest_m <= 0.045f);
        }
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
    CHECK(trailing < PLAY_STEPS / 2000);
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
    CHECK(leg_m < 30 * SIM_DT_S);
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
    sim_place_hero(&p->sim, (Vec2){ MAP_POSTS / 2.0f, MAP_POSTS / 2.0f });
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

static float hip_height(const Play *p) {
    return p->sim.gait.body.joint[JOINT_PELVIS].z - sim_hero_motion(&p->sim).pos.z;
}

/* how far the middle joint lies off the line between the other two, along `way` */
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way) {
    const Vec3 line = vec3_norm(vec3_sub(end, root)), bend = vec3_sub(middle, root);
    return vec3_dot(vec3_sub(bend, vec3_scale(line, vec3_dot(bend, line))), way);
}
