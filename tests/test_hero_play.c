/* Minutes of random play, keys changing at any moment: what must hold in every step whatever she is
 * asked to do. The numbers of steady walking and running are in test_hero_gait.c. */
#include "check.h"

#include "clock.h"
#include "hero_gait.h"
#include "physics_constants.h"
#include "rng.h"

#define PLAY_STEPS (5 * 60 * SIM_HZ)
#define MAP_POSTS 256
#define EDGE_M 40.0f     /* nearer to the edge than this she is sent back */
#define PUSH_MPS2 6.4f   /* what her shoes hold */
#define EASE_S 0.25f     /* and how she comes to a speed */
#define JUMP_SHARE 0.15f /* of the changes of keys */

typedef struct {  /* what moves her */
    bool at_once; /* every new speed within one step, or as fast as she can push */
    bool jumps;
    float most_mps; /* she is not asked to go faster */
} Mover;

typedef struct {
    Terrain ground;
    HeroGait gait;
    HeroMotion motion;
    Rng rng;
    Vec2 wanted_mps;
    float keys_for_s; /* how long the keys stay as they are */
} Play;

static const Mover WALKER = { false, false, 1.35f };
static const Mover MOVERS[] = {
    { true, false, 9 }, { false, false, 9 }, { true, true, 9 }, { false, true, 9 }
};
enum { MOVER_COUNT = sizeof MOVERS / sizeof MOVERS[0] };

static bool play_setup(Play *fixture);
static void play_teardown(Play *fixture);
static void raise_hills(Play *p);
static void play_a_step(Play *p, Mover mover);
static void press_other_keys(Play *p, Mover mover);
static Vec2 towards(Vec2 vel, Vec2 wanted);
static float hip_height(const Play *p);
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way);

FIXTURE(Play, play_setup, play_teardown)

/* Her head and trunk go with them: 2.5 cm are 2 pixels at the default zoom. Their speed changes by
 * little more either, so they do not start or stop with a jerk. */
TEST_F(Play, hips_never_jump) {
    for (int32_t hilly = 0; hilly < 2; hilly++) {
        for (int32_t i = 0; i < MOVER_COUNT; i++) {
            float height_m = hip_height(fixture), moved_m = 0;
            float farthest_m = 0, hardest_m = 0;
            for (int32_t step = 0; step < PLAY_STEPS; step++) {
                play_a_step(fixture, MOVERS[i]);
                const float move_m = hip_height(fixture) - height_m;
                farthest_m = fmaxf(farthest_m, -move_m);
                hardest_m = fmaxf(hardest_m, fabsf(move_m - moved_m));
                moved_m = move_m;
                height_m = hip_height(fixture);
            }
            CHECK(farthest_m <= 0.025f);
            CHECK(hardest_m <= 0.04f);
        }
        raise_hills(fixture);
    }
}

/* both legs stay under her: she is never pulled along behind them, nor sits */
TEST_F(Play, hips_stay_up_and_a_foot_near_them) {
    int32_t low = 0, trailing = 0;
    for (int32_t step = 0; step < PLAY_STEPS; step++) {
        play_a_step(fixture, MOVERS[1]);
        const Vec3 *joint = fixture->gait.body.joint;
        const Vec2 way = vec2_norm((Vec2){ fixture->motion.vel.x, fixture->motion.vel.y });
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
        const Foot *foot = fixture->gait.foot;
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
        play_a_step(fixture, MOVERS[2]);
        const Vec3 *joint = fixture->gait.body.joint;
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
        play_a_step(fixture, MOVERS[0]);
        const Skeleton *body = &fixture->gait.body;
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
        play_a_step(fixture, MOVERS[step / (PLAY_STEPS / 2)]);
        const Skeleton *body = &fixture->gait.body;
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
        const Vec3 from = fixture->motion.pos;
        play_a_step(fixture, MOVERS[1]);
        const Vec3 moved = vec3_sub(fixture->motion.pos, from);
        const Skeleton *body = &fixture->gait.body;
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
    if (!terrain_init(&fixture->ground, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    rng_seed(&fixture->rng, 11);
    fixture->motion =
        (HeroMotion){ .pos = { MAP_POSTS / 2.0f, MAP_POSTS / 2.0f, 0 }, .grounded = true };
    hero_gait_stand(&fixture->gait, &fixture->motion, &fixture->ground);
    return true;
}

static void play_teardown(Play *fixture) {
    terrain_shutdown(&fixture->ground);
}

/* up to 20 degrees steep */
static void raise_hills(Play *p) {
    Terrain *t = &p->ground;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        const float x = (float)(i % t->posts_x), y = (float)(i / t->posts_x);
        t->height[i] = 1.2f * sinf(0.3f * x) * cosf(0.27f * y);
    }
    terrain_update_height_bounds(t);
    p->motion.pos.z = terrain_height(t, p->motion.pos.x, p->motion.pos.y);
    p->motion.grounded = true;
    hero_gait_stand(&p->gait, &p->motion, t);
}

static void play_a_step(Play *p, Mover mover) {
    HeroMotion *m = &p->motion;
    p->keys_for_s -= SIM_DT_S;
    if (p->keys_for_s <= 0) {
        press_other_keys(p, mover);
    }
    if (m->grounded) {
        const Vec2 vel = { m->vel.x, m->vel.y };
        const Vec2 next = mover.at_once ? p->wanted_mps : towards(vel, p->wanted_mps);
        m->vel = (Vec3){ next.x, next.y, 0 };
    } else {
        m->vel.z -= GRAVITY_MPS2 * SIM_DT_S;
    }
    m->pos = vec3_add(m->pos, vec3_scale(m->vel, SIM_DT_S));
    const float ground_m = terrain_height(&p->ground, m->pos.x, m->pos.y);
    m->grounded = m->grounded || m->pos.z <= ground_m;
    m->pos.z = m->grounded ? ground_m : m->pos.z;
    hero_gait_step(&p->gait, m, &p->ground, SIM_DT_S);
}

/* stop, walk, run or sprint in one of eight directions, for a tenth of a second to one and a half
 */
static void press_other_keys(Play *p, Mover mover) {
    static const float SPEEDS_MPS[] = { 0, 1.35f, 1.35f, 1.35f, 4.5f, 4.5f, 4.5f, 6.5f };
    HeroMotion *m = &p->motion;
    const float speed_mps = fminf(SPEEDS_MPS[rng_u32(&p->rng) % 8], mover.most_mps);
    const float way_rad = (float)(rng_u32(&p->rng) % 8) * PI_F / 4;
    Vec2 way = { cosf(way_rad), sinf(way_rad) };
    const Vec2 to_middle = { MAP_POSTS / 2.0f - m->pos.x, MAP_POSTS / 2.0f - m->pos.y };
    if (vec2_len(to_middle) > MAP_POSTS / 2.0f - EDGE_M) {
        way = vec2_norm(to_middle);
    }
    p->wanted_mps = vec2_scale(way, speed_mps);
    p->keys_for_s = rng_range(&p->rng, 0.1f, 1.5f);
    if (speed_mps > 0) {
        m->facing_rad = atan2f(way.y, way.x);
    }
    if (mover.jumps && m->grounded && rng_unit(&p->rng) < JUMP_SHARE) {
        m->vel.z = 4;
        m->grounded = false;
    }
}

static Vec2 towards(Vec2 vel, Vec2 wanted) {
    const Vec2 gap = vec2_sub(wanted, vel);
    const float push_mps2 = vec2_len(gap) / EASE_S;
    const float share = push_mps2 > PUSH_MPS2 ? PUSH_MPS2 / push_mps2 : 1;
    return vec2_add(vel, vec2_scale(gap, share * SIM_DT_S / EASE_S));
}

static float hip_height(const Play *p) {
    return p->gait.body.joint[JOINT_PELVIS].z - p->motion.pos.z;
}

/* how far the middle joint lies off the line between the other two, along `way` */
static float off_the_line(Vec3 root, Vec3 middle, Vec3 end, Vec3 way) {
    const Vec3 line = vec3_norm(vec3_sub(end, root)), bend = vec3_sub(middle, root);
    return vec3_dot(vec3_sub(bend, vec3_scale(line, vec3_dot(bend, line))), way);
}
